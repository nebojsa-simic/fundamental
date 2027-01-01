#include "fundamental/console/console.h"
#include "fundamental/http/http.h"
#include "fundamental/memory/memory.h"
#include "fundamental/network/network.h"
#include "fundamental/string/string.h"
#include "fundamental/tls/tls.h"

#include "http_test_doubles.h"
#include "network_peer.h"

static int g_fails = 0;
static const char kZeroBody[1024] = { 0 };

#define CHECK(cond, name)                 \
	do {                                  \
		if (!(cond)) {                    \
			fun_console_write("FAIL ");   \
			fun_console_write_line(name); \
			g_fails++;                    \
		} else {                          \
			fun_console_write("ok   ");   \
			fun_console_write_line(name); \
		}                                 \
	} while (0)

/* ------------------------------------------------------------------
 * Loopback peer: canned HTTP responses keyed by path, plus the raw
 * close/timeout behaviours. The peer itself is a per-platform test unit
 * (tests/test_peer_<platform>.c, selected by the build scripts).
 * ------------------------------------------------------------------ */

typedef enum {
	PEER_NORMAL,
	PEER_SHORT_CLOSE,
	PEER_SHORT_RESET,
	PEER_CLOSE_BODY,
	PEER_CLOSE_BODY_RESET,
	PEER_HOLD
} PeerMode;

static int read_request_head(TestPeerConn *conn, char *req, size_t cap)
{
	size_t len = 0;

	while (len < cap - 1) {
		char b;

		if (fun_test_peer_wait_readable(conn, 1000) <= 0)
			break;
		if (fun_test_peer_recv(conn, &b, 1) <= 0)
			break;
		req[len++] = b;
		if (len >= 4 &&
			fun_memory_compare((Memory)(req + len - 4), (Memory) "\r\n\r\n", 4)
					.value == 0)
			break;
	}
	req[len] = '\0';
	return (int)len;
}

static void serve_http(TestPeerConn *conn, void *state)
{
	PeerMode mode = *(PeerMode *)state;
	char req[1024];
	const char *path = "/";
	const char *response = NULL;
	char large[256];

	if (mode == PEER_HOLD)
		return; /* keep the connection open, never respond */

	if (read_request_head(conn, req, sizeof(req)) == 0) {
		fun_test_peer_close(conn);
		return;
	}

	/* Parse the path from "GET /path HTTP/1.1". */
	{
		StringPosition sp = fun_string_index_of(req, " ", 0);

		if (sp >= 0) {
			StringPosition sp2 = fun_string_index_of(req, " ", sp + 1);

			if (sp2 >= 0)
				req[sp2] = '\0';
			path = req + sp + 1;
		}
	}

	switch (mode) {
	case PEER_SHORT_CLOSE:
	case PEER_SHORT_RESET:
		response = "HTTP/1.1 200 OK\r\nContent-Length: 100\r\n"
				   "\r\nshort";
		break;
	case PEER_CLOSE_BODY:
	case PEER_CLOSE_BODY_RESET:
		response = "HTTP/1.1 200 OK\r\n\r\npartial-no-length";
		break;
	default:
		if (fun_string_index_of(path, "/redirect", 0) == 0) {
			response = "HTTP/1.1 302 Found\r\nLocation: /ok\r\n"
					   "Content-Length: 0\r\n\r\n";
		} else if (fun_string_index_of(path, "/chunked", 0) == 0) {
			response = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n"
					   "\r\n5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n";
		} else if (fun_string_index_of(path, "/large", 0) == 0) {
			const char *head = "HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n";
			size_t head_len = (size_t)fun_string_length(head);

			fun_string_copy(head, large, sizeof(large));
			for (int i = 0; i < 100; i++)
				large[head_len + (size_t)i] = 'A';
			large[head_len + 100] = '\0';
			response = large;
		} else {
			response = "HTTP/1.1 200 OK\r\nContent-Length: 11\r\n"
					   "\r\nhello world";
		}
		break;
	}

	fun_test_peer_send(conn, response, (size_t)fun_string_length(response));
	if (mode == PEER_CLOSE_BODY_RESET)
		/* Give the client time to consume the response head, so the
		 * abort lands mid-body (where the close-only absorb rule is
		 * exercised) instead of failing the status/head read. */
		(void)fun_test_peer_wait_readable(conn, 200);
	if (mode == PEER_SHORT_RESET || mode == PEER_CLOSE_BODY_RESET)
		fun_test_peer_abort(conn);
	else
		fun_test_peer_close(conn);
}

static int do_get(uint16_t port, const char *path, char *body, size_t cap,
				  HttpResponse *resp)
{
	HttpGet req;
	AsyncResult r;

	req = (HttpGet){ 0 };
	req.address.family = NETWORK_ADDRESS_IPV4;
	req.address.bytes[0] = 127;
	req.address.bytes[1] = 0;
	req.address.bytes[2] = 0;
	req.address.bytes[3] = 1;
	req.address.port = port;
	req.host = "127.0.0.1";
	req.path = path;
	req.use_tls = 0;

	r = fun_http_get(&req, body, cap, resp);
	fun_async_await(&r, 5000);
	return r.status == ASYNC_COMPLETED;
}

static HttpGet make_local_req(uint16_t port, const char *path)
{
	HttpGet req;
	req = (HttpGet){ 0 };
	req.address.family = NETWORK_ADDRESS_IPV4;
	req.address.bytes[0] = 127;
	req.address.bytes[1] = 0;
	req.address.bytes[2] = 0;
	req.address.bytes[3] = 1;
	req.address.port = port;
	req.host = "127.0.0.1";
	req.path = path;
	req.use_tls = 0;
	return req;
}

/* Content-Length body cut short by a graceful close → NETWORK_CLOSED */
static void test_close_sized_body_reports_closed(void)
{
	PeerMode mode = PEER_SHORT_CLOSE;
	TestPeer *peer;
	uint16_t sport = 0;
	char body[64];
	HttpResponse resp = { 0 };
	HttpGet req;
	AsyncResult r;

	peer = fun_test_peer_start(serve_http, &mode, &sport);
	if (!peer) {
		CHECK(0, "peer start");
		return;
	}
	req = make_local_req(sport, "/shortclose");
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	r = fun_http_get(&req, body, sizeof(body), &resp);
	fun_async_await(&r, 5000);
	CHECK(r.status == ASYNC_ERROR && r.error.code == ERROR_CODE_NETWORK_CLOSED,
		  "close during sized body -> NETWORK_CLOSED");
	fun_test_peer_stop(peer);
}

/* Content-Length body interrupted by a reset → NETWORK_RECEIVE_FAILED */
static void test_reset_mid_sized_body_reports_failed(void)
{
	PeerMode mode = PEER_SHORT_RESET;
	TestPeer *peer;
	uint16_t sport = 0;
	char body[64];
	HttpResponse resp = { 0 };
	HttpGet req;
	AsyncResult r;

	peer = fun_test_peer_start(serve_http, &mode, &sport);
	if (!peer) {
		CHECK(0, "peer start");
		return;
	}
	req = make_local_req(sport, "/shortreset");
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	r = fun_http_get(&req, body, sizeof(body), &resp);
	fun_async_await(&r, 5000);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_NETWORK_RECEIVE_FAILED,
		  "reset during sized body -> NETWORK_RECEIVE_FAILED");
	fun_test_peer_stop(peer);
}

/* Close-delimited body ends with a graceful close → completed */
static void test_close_delimited_graceful_completes(void)
{
	PeerMode mode = PEER_CLOSE_BODY;
	TestPeer *peer;
	uint16_t sport = 0;
	char body[64];
	HttpResponse resp = { 0 };
	HttpGet req;
	AsyncResult r;

	peer = fun_test_peer_start(serve_http, &mode, &sport);
	if (!peer) {
		CHECK(0, "peer start");
		return;
	}
	req = make_local_req(sport, "/closebody");
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	r = fun_http_get(&req, body, sizeof(body), &resp);
	fun_async_await(&r, 5000);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.body_length == 17 &&
			  fun_memory_compare((Memory)body, (Memory) "partial-no-length", 17)
					  .value == 0,
		  "close-delimited body completes on close");
	fun_test_peer_stop(peer);
}

/* Close-delimited body cut by a reset → NETWORK_RECEIVE_FAILED */
static void test_close_delimited_reset_reports_failed(void)
{
	PeerMode mode = PEER_CLOSE_BODY_RESET;
	TestPeer *peer;
	uint16_t sport = 0;
	char body[64];
	HttpResponse resp = { 0 };
	HttpGet req;
	AsyncResult r;

	peer = fun_test_peer_start(serve_http, &mode, &sport);
	if (!peer) {
		CHECK(0, "peer start");
		return;
	}
	req = make_local_req(sport, "/closebodyreset");
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	r = fun_http_get(&req, body, sizeof(body), &resp);
	fun_async_await(&r, 5000);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_NETWORK_RECEIVE_FAILED,
		  "reset during close-delimited body -> NETWORK_RECEIVE_FAILED");
	fun_test_peer_stop(peer);
}

/* ------------------------------------------------------------------
 * Scripted redirect peer: records each request path, Host header, extra
 * header presence and TLS usage, and can send plain or TLS-framed canned
 * responses (plaintext record pass-through).
 * ------------------------------------------------------------------ */

#define PEER_MAX_REQUESTS 16
#define PEER_RESPONSE_CAP 12000

#define PEER_RESP_REDIRECT_THEN_FINAL 0
#define PEER_RESP_REDIRECT_THEN_NO_LOCATION 1
#define PEER_RESP_FINAL_ONLY 2

typedef struct {
	int mode;
	int status_code;
	int redirect_count;
	const char *location;
	int include_location;
	const char *final_body;
	int big_header_bytes;
	int first_is_tls;
	int later_is_tls;
	int connections;
	int requests;
	char paths[PEER_MAX_REQUESTS][2048];
	char hosts[PEER_MAX_REQUESTS][320];
	int extras[PEER_MAX_REQUESTS];
	int tls_used[PEER_MAX_REQUESTS];
} PeerState;

static PeerState g_ps;

static int str_is(const char *actual, const char *expected)
{
	if (!actual || !expected)
		return 0;
	return fun_string_compare(actual, expected) == 0;
}

static int body_is(const char *body, size_t len, const char *expected)
{
	size_t elen = (size_t)fun_string_length(expected);

	if (len != elen)
		return 0;
	if (elen == 0)
		return 1;
	return fun_memory_compare((Memory)body, (Memory)expected, elen).value == 0;
}

static void append_str(char *dst, size_t *pos, size_t cap, const char *s)
{
	while (*s && *pos + 1 < cap)
		dst[(*pos)++] = *s++;
}

static void append_chars(char *dst, size_t *pos, size_t cap, char c,
						 size_t count)
{
	while (count > 0 && *pos + 1 < cap) {
		dst[(*pos)++] = c;
		count--;
	}
}

static int peer_read_exact(TestPeerConn *conn, uint8_t *buf, size_t n)
{
	size_t got = 0;

	while (got < n) {
		int r;
		if (fun_test_peer_wait_readable(conn, 1000) <= 0)
			return -1;
		r = fun_test_peer_recv(conn, buf + got, n - got);
		if (r <= 0)
			return -1;
		got += (size_t)r;
	}
	return 0;
}

static int has_head_end(const char *s, size_t len)
{
	if (len < 4)
		return 0;
	for (size_t i = 0; i + 4 <= len; i++) {
		if (s[i] == '\r' && s[i + 1] == '\n' && s[i + 2] == '\r' &&
			s[i + 3] == '\n')
			return 1;
	}
	return 0;
}

static int peer_read_head_plain(TestPeerConn *conn, char *req, size_t cap,
								size_t *out_len)
{
	size_t len = 0;

	while (len + 1 < cap) {
		char b;
		if (fun_test_peer_wait_readable(conn, 1000) <= 0)
			break;
		if (fun_test_peer_recv(conn, &b, 1) <= 0)
			break;
		req[len++] = b;
		if (has_head_end(req, len))
			break;
	}
	req[len] = '\0';
	*out_len = len;
	return len > 0;
}

static int peer_read_head_tls(TestPeerConn *conn, char *req, size_t cap,
							  size_t *out_len)
{
	size_t len = 0;

	while (len + 1 < cap) {
		uint8_t hdr[TLS_RECORD_HEADER_LEN];
		uint8_t ctype = 0;
		size_t plen = 0;
		if (peer_read_exact(conn, hdr, sizeof(hdr)) != 0)
			break;
		if (fun_tls_record_parse_header(hdr, &ctype, &plen) != TLS_RECORD_OK)
			break;
		if (plen > cap - 1 - len)
			break;
		if (peer_read_exact(conn, (uint8_t *)req + len, plen) != 0)
			break;
		len += plen;
		req[len] = '\0';
		if (has_head_end(req, len))
			break;
	}
	req[len] = '\0';
	*out_len = len;
	return len > 0;
}

static int peer_ci_eq(const char *a, const char *b, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		uint8_t ca = (uint8_t)a[i];
		uint8_t cb = (uint8_t)b[i];
		if (ca >= 'A' && ca <= 'Z')
			ca = (uint8_t)(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'Z')
			cb = (uint8_t)(cb - 'A' + 'a');
		if (ca != cb)
			return 0;
	}
	return 1;
}

static void peer_record_request(PeerState *st, int slot, const char *req,
								size_t len, int tls)
{
	size_t p = 0;
	size_t start;
	size_t end;
	size_t line;
	int has_extra = 0;

	while (p < len && req[p] != ' ')
		p++;
	start = p + 1;
	end = start;
	while (end < len && req[end] != ' ')
		end++;
	if (end >= start) {
		size_t n = end - start;
		if (n > 2047)
			n = 2047;
		for (size_t i = 0; i < n; i++)
			st->paths[slot][i] = req[start + i];
		st->paths[slot][n] = '\0';
	} else {
		st->paths[slot][0] = '\0';
	}

	st->hosts[slot][0] = '\0';
	st->extras[slot] = 0;
	st->tls_used[slot] = tls;

	line = 0;
	while (line + 1 < len && !(req[line] == '\r' && req[line + 1] == '\n'))
		line++;
	if (line + 1 < len)
		line += 2;
	while (line < len) {
		size_t eol = line;
		size_t colon;

		while (eol + 1 < len && !(req[eol] == '\r' && req[eol + 1] == '\n'))
			eol++;
		if (eol == line)
			break;
		colon = line;
		while (colon < eol && req[colon] != ':')
			colon++;
		if (colon < eol) {
			size_t nlen = colon - line;
			size_t vs = colon + 1;
			size_t ve = eol;
			while (vs < eol && (req[vs] == ' ' || req[vs] == '\t'))
				vs++;
			while (ve > vs && (req[ve - 1] == ' ' || req[ve - 1] == '\t'))
				ve--;
			if (nlen == 4 && peer_ci_eq(req + line, "Host", 4)) {
				size_t vn = ve - vs;
				if (vn > 319)
					vn = 319;
				for (size_t i = 0; i < vn; i++)
					st->hosts[slot][i] = req[vs + i];
				st->hosts[slot][vn] = '\0';
			} else if (nlen == 12 &&
					   peer_ci_eq(req + line, "X-Test-Extra", 12)) {
				has_extra = 1;
			}
		}
		if (eol + 1 >= len)
			break;
		line = eol + 2;
	}
	st->extras[slot] = has_extra;
}

static int peer_send_tls_data(TestPeerConn *conn, const uint8_t *data,
							  size_t len)
{
	size_t off = 0;

	while (off < len) {
		size_t chunk = len - off;
		uint8_t hdr[TLS_RECORD_HEADER_LEN];

		if (chunk > TLS_MAX_PLAINTEXT)
			chunk = TLS_MAX_PLAINTEXT;
		hdr[0] = TLS_CONTENT_APPLICATION_DATA;
		hdr[1] = TLS_VERSION_MAJOR;
		hdr[2] = TLS_VERSION_MINOR;
		hdr[3] = (uint8_t)((chunk >> 8) & 0xFF);
		hdr[4] = (uint8_t)(chunk & 0xFF);
		if (fun_test_peer_send(conn, hdr, sizeof(hdr)) < 0)
			return -1;
		if (fun_test_peer_send(conn, data + off, chunk) < 0)
			return -1;
		off += chunk;
	}
	return 0;
}

static void serve_scripted(TestPeerConn *conn, void *vstate)
{
	PeerState *st = (PeerState *)vstate;
	int conn_index = st->connections;
	int tls = (conn_index == 0) ? st->first_is_tls : st->later_is_tls;
	char req[4096];
	size_t req_len = 0;
	char resp[PEER_RESPONSE_CAP];
	size_t pos = 0;
	char code_buf[16];
	char clen_buf[16];
	int idx;
	int include_loc = 0;
	int is_final = 0;
	int status;
	int with_loc;
	const char *body;
	const char *location;

	st->connections++;
	if (tls) {
		if (!peer_read_head_tls(conn, req, sizeof(req), &req_len)) {
			fun_test_peer_close(conn);
			return;
		}
	} else {
		if (!peer_read_head_plain(conn, req, sizeof(req), &req_len)) {
			fun_test_peer_close(conn);
			return;
		}
	}
	idx = st->requests;
	if (idx < PEER_MAX_REQUESTS)
		peer_record_request(st, idx, req, req_len, tls);
	st->requests++;

	status = st->status_code;
	if (st->mode == PEER_RESP_REDIRECT_THEN_FINAL) {
		with_loc = (st->redirect_count < 0 || (idx + 1) <= st->redirect_count);
		if (with_loc) {
			include_loc = 1;
			is_final = 0;
		} else {
			status = 200;
			include_loc = 0;
			is_final = 1;
		}
	} else if (st->mode == PEER_RESP_REDIRECT_THEN_NO_LOCATION) {
		with_loc = (st->redirect_count < 0 || (idx + 1) <= st->redirect_count);
		include_loc = with_loc;
		is_final = !with_loc;
	} else {
		include_loc = st->include_location;
		is_final = 1;
	}

	body = st->final_body ? st->final_body : "final-body";
	location = st->location ? st->location : "";

	append_str(resp, &pos, sizeof(resp), "HTTP/1.1 ");
	fun_string_from_int((int64_t)status, 10, code_buf, sizeof(code_buf));
	append_str(resp, &pos, sizeof(resp), code_buf);
	append_str(resp, &pos, sizeof(resp), " X\r\n");
	if (include_loc) {
		append_str(resp, &pos, sizeof(resp), "Location: ");
		append_str(resp, &pos, sizeof(resp), location);
		append_str(resp, &pos, sizeof(resp), "\r\n");
	}
	if (st->big_header_bytes > 0) {
		append_str(resp, &pos, sizeof(resp), "X-Pad: ");
		append_chars(resp, &pos, sizeof(resp), 'A',
					 (size_t)st->big_header_bytes);
		append_str(resp, &pos, sizeof(resp), "\r\n");
	}
	if (is_final) {
		append_str(resp, &pos, sizeof(resp), "Content-Length: ");
		fun_string_from_int((int64_t)fun_string_length(body), 10, clen_buf,
							sizeof(clen_buf));
		append_str(resp, &pos, sizeof(resp), clen_buf);
		append_str(resp, &pos, sizeof(resp), "\r\n\r\n");
		append_str(resp, &pos, sizeof(resp), body);
	} else {
		append_str(resp, &pos, sizeof(resp), "Content-Length: 0\r\n\r\n");
	}

	if (tls)
		(void)peer_send_tls_data(conn, (const uint8_t *)resp, pos);
	else
		(void)fun_test_peer_send(conn, resp, pos);
	fun_test_peer_close(conn);
}

static void peer_init(PeerState *st, int mode, int status, const char *location,
					  int redirect_count, int first_tls, int later_tls)
{
	st->mode = mode;
	st->status_code = status;
	st->location = location;
	st->redirect_count = redirect_count;
	st->include_location = 0;
	st->final_body = "final-body";
	st->big_header_bytes = 0;
	st->first_is_tls = first_tls;
	st->later_is_tls = later_tls;
	st->connections = 0;
	st->requests = 0;
}

static TestPeer *start_scripted_peer(PeerState *st, uint16_t *port)
{
	TestPeer *peer;

	fun_http_test_reset();
	peer = fun_test_peer_start(serve_scripted, st, port);
	if (peer && port)
		fun_http_test_dns_set_connect_port_override(*port);
	return peer;
}

static AsyncResult await_local_get(uint16_t port, const char *host,
								   const char *path, int use_tls,
								   const char *extra_headers, char *body,
								   size_t cap, HttpResponse *resp)
{
	HttpGet req = { 0 };
	AsyncResult r;

	req.address.family = NETWORK_ADDRESS_IPV4;
	req.address.bytes[0] = 127;
	req.address.bytes[1] = 0;
	req.address.bytes[2] = 0;
	req.address.bytes[3] = 1;
	req.address.port = port;
	req.host = host;
	req.path = path;
	req.use_tls = use_tls;
	req.extra_headers = extra_headers;
	r = fun_http_get(&req, body, cap, resp);
	fun_async_await(&r, 5000);
	return r;
}

/* ------------------------------------------------------------------
 * Redirect tests
 * ------------------------------------------------------------------ */

static void test_status_followed(int code, const char *name)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, code, "/ok", 1, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, name);
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 && st->requests == 2 &&
			  str_is(st->paths[1], "/ok") &&
			  body_is(body, resp.body_length, "final-body"),
		  name);
}

static void test_status_without_location_final(int code, const char *name)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_NO_LOCATION, code, NULL, 0, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, name);
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == code &&
			  resp.redirects_followed == 0 && st->requests == 1 &&
			  fun_http_test_dns_call_count() == 0 &&
			  body_is(body, resp.body_length, "final-body"),
		  name);
}

static void test_no_location_at_limit(int code, const char *name)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_NO_LOCATION, code, "/next", 10, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, name);
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == code &&
			  resp.redirects_followed == 10 && st->requests == 11 &&
			  fun_http_test_dns_call_count() == 0 &&
			  body_is(body, resp.body_length, "final-body"),
		  name);
}

static void test_non_redirect_3xx_with_location(int code, const char *location,
												const char *name)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_FINAL_ONLY, code, location, 0, 0, 0);
	st->include_location = 1;
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, name);
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == code &&
			  resp.redirects_followed == 0 && st->requests == 1 &&
			  fun_http_test_dns_call_count() == 0 &&
			  body_is(body, resp.body_length, "final-body"),
		  name);
}

static void test_redirect_limit_exhaustion(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, "/next", -1, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "redirect limit exhaustion");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_TLS_PROTOCOL_ERROR &&
			  st->requests == 11 && fun_http_test_dns_call_count() == 0,
		  "redirect limit exhaustion errors");
}

static void check_redirect_rejected(const char *name, const char *location,
									int initial_tls)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	int ok;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, location, 1, initial_tls,
			  initial_tls);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, name);
		return;
	}
	r = await_local_get(port, "origin.example", "/start", initial_tls, NULL,
						body, sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = r.status == ASYNC_ERROR &&
		 r.error.code == ERROR_CODE_TLS_PROTOCOL_ERROR &&
		 fun_http_test_dns_call_count() == 0 && st->requests == 1 &&
		 st->connections == 1;
	CHECK(ok, name);
}

static void test_same_host_absolute_plain(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "http://same.example/next", 1, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "same-host absolute redirect");
		return;
	}
	r = await_local_get(port, "same.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 && st->requests == 2 &&
			  fun_http_test_dns_call_count() == 0 &&
			  str_is(st->paths[1], "/next") &&
			  str_is(st->hosts[1], st->hosts[0]) &&
			  body_is(body, resp.body_length, "final-body"),
		  "same-host absolute redirect");
}

static void test_same_host_explicit_port_ignored(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://same.example:8443/next", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "same-host explicit port ignored");
		return;
	}
	r = await_local_get(port, "same.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 && st->requests == 2 &&
			  fun_http_test_dns_call_count() == 0 &&
			  str_is(st->paths[1], "/next") &&
			  str_is(st->hosts[1], st->hosts[0]) &&
			  fun_http_test_tls_hostname_count() == 2 &&
			  str_is(fun_http_test_tls_hostname_at(0), "same.example") &&
			  str_is(fun_http_test_tls_hostname_at(1), "same.example") &&
			  body_is(body, resp.body_length, "final-body"),
		  "same-host explicit port ignored");
}

static void test_same_host_explicit_port_ignored_plain(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	char loc[64] = { 0 };
	char port_str[16];
	char other_str[16];
	char expected_host[64] = { 0 };
	size_t pos = 0;
	uint16_t other_port = 8080;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, NULL, 1, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "same-host explicit port ignored plain HTTP");
		return;
	}
	if (port == other_port)
		other_port = 8081;
	fun_string_from_int((int64_t)port, 10, port_str, sizeof(port_str));
	fun_string_from_int((int64_t)other_port, 10, other_str, sizeof(other_str));
	append_str(loc, &pos, sizeof(loc), "http://127.0.0.1:");
	append_str(loc, &pos, sizeof(loc), other_str);
	append_str(loc, &pos, sizeof(loc), "/next");
	st->location = loc;
	pos = 0;
	append_str(expected_host, &pos, sizeof(expected_host), "127.0.0.1:");
	append_str(expected_host, &pos, sizeof(expected_host), port_str);

	r = await_local_get(port, "127.0.0.1", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 && st->requests == 2 &&
			  fun_http_test_dns_call_count() == 0 &&
			  str_is(st->paths[1], "/next") &&
			  str_is(st->hosts[0], expected_host) &&
			  str_is(st->hosts[1], expected_host) &&
			  body_is(body, resp.body_length, "final-body"),
		  "same-host explicit port ignored plain HTTP");
}

static void test_mixed_case_same_host_extra_headers(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	const char *extra = "X-Test-Extra: secret\r\n";

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://SAME.example/path", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "mixed-case same-host redirect");
		return;
	}
	r = await_local_get(port, "same.example", "/start", 1, extra, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 && st->requests == 2 &&
			  fun_http_test_dns_call_count() == 0 &&
			  str_is(st->paths[1], "/path") &&
			  str_is(st->hosts[1], st->hosts[0]) &&
			  fun_http_test_tls_hostname_count() == 2 &&
			  str_is(fun_http_test_tls_hostname_at(0), "same.example") &&
			  str_is(fun_http_test_tls_hostname_at(1), "same.example") &&
			  st->extras[0] == 1 && st->extras[1] == 1 &&
			  body_is(body, resp.body_length, "final-body"),
		  "mixed-case same-host redirect keeps host/SNI/extra headers");
}

static void test_uppercase_http_same_host(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "HTTP://SAME.example/path", 1, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "uppercase HTTP same-host redirect");
		return;
	}
	r = await_local_get(port, "same.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 && st->requests == 2 &&
			  fun_http_test_dns_call_count() == 0 &&
			  str_is(st->paths[1], "/path") &&
			  str_is(st->hosts[1], st->hosts[0]) &&
			  body_is(body, resp.body_length, "final-body"),
		  "uppercase HTTP same-host redirect");
}

static void test_same_host_empty_path_and_protocol_relative(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	int ok;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, "https://same.example", 1,
			  1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "same-host empty path and protocol-relative");
		return;
	}
	r = await_local_get(port, "same.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(st->paths[1], "/") && fun_http_test_dns_call_count() == 0 &&
		 str_is(st->hosts[1], st->hosts[0]) &&
		 fun_http_test_tls_hostname_count() == 2 &&
		 str_is(fun_http_test_tls_hostname_at(1), "same.example");

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, "//other.example/path", 1,
			  0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "same-host empty path and protocol-relative");
		return;
	}
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	resp = (HttpResponse){ 0 };
	r = await_local_get(port, "same.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = ok && r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(st->paths[1], "//other.example/path") &&
		 fun_http_test_dns_call_count() == 0 &&
		 str_is(st->hosts[1], st->hosts[0]);
	CHECK(ok, "same-host empty path and protocol-relative path");
}

static void test_cross_host_https_default_port(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://other.example/path", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "cross-host HTTPS redirect");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 &&
			  body_is(body, resp.body_length, "final-body") &&
			  st->requests == 2 && st->connections == 2 &&
			  fun_http_test_dns_call_count() == 1 &&
			  str_is(fun_http_test_dns_host_at(0), "other.example") &&
			  fun_http_test_dns_port_at(0) == 443 &&
			  fun_http_test_tls_hostname_count() == 2 &&
			  str_is(fun_http_test_tls_hostname_at(0), "origin.example") &&
			  str_is(fun_http_test_tls_hostname_at(1), "other.example") &&
			  str_is(st->paths[1], "/path") &&
			  str_is(st->hosts[1], "other.example"),
		  "cross-host HTTPS redirect");
}

static void test_cross_host_https_explicit_port(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://other.example:8443/path", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "cross-host HTTPS explicit port");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  body_is(body, resp.body_length, "final-body") &&
			  st->requests == 2 && fun_http_test_dns_call_count() == 1 &&
			  str_is(fun_http_test_dns_host_at(0), "other.example") &&
			  fun_http_test_dns_port_at(0) == 8443 &&
			  fun_http_test_tls_hostname_count() == 2 &&
			  str_is(fun_http_test_tls_hostname_at(1), "other.example") &&
			  str_is(st->paths[1], "/path") &&
			  str_is(st->hosts[1], "other.example:8443"),
		  "cross-host HTTPS explicit port");
}

static void test_cross_host_https_explicit_default_port(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://other.example:443/path", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "explicit default port omitted from Host");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  body_is(body, resp.body_length, "final-body") &&
			  st->requests == 2 && fun_http_test_dns_call_count() == 1 &&
			  fun_http_test_dns_port_at(0) == 443 &&
			  str_is(st->paths[1], "/path") &&
			  str_is(st->hosts[1], "other.example"),
		  "explicit default port omitted from Host");
}

static void test_cross_host_https_ipv4_literal(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	char loc[64] = { 0 };
	char port_str[16];
	char expected_host[64] = { 0 };
	size_t pos = 0;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, NULL, 1, 0, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "cross-host HTTPS IPv4-literal redirect");
		return;
	}
	fun_string_from_int((int64_t)port, 10, port_str, sizeof(port_str));
	append_str(loc, &pos, sizeof(loc), "https://127.0.0.1:");
	append_str(loc, &pos, sizeof(loc), port_str);
	append_str(loc, &pos, sizeof(loc), "/v4");
	st->location = loc;
	pos = 0;
	append_str(expected_host, &pos, sizeof(expected_host), "127.0.0.1:");
	append_str(expected_host, &pos, sizeof(expected_host), port_str);

	r = await_local_get(port, "origin.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 &&
			  body_is(body, resp.body_length, "final-body") &&
			  st->requests == 2 && st->connections == 2 &&
			  fun_http_test_dns_call_count() == 1 &&
			  str_is(fun_http_test_dns_host_at(0), "127.0.0.1") &&
			  fun_http_test_dns_port_at(0) == port &&
			  fun_http_test_tls_hostname_count() == 1 &&
			  str_is(fun_http_test_tls_hostname_at(0), "127.0.0.1") &&
			  str_is(st->paths[1], "/v4") &&
			  str_is(st->hosts[1], expected_host),
		  "cross-host HTTPS IPv4-literal redirect");
}

static void test_cross_host_https_empty_path_and_query(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	int ok;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, "https://other.example",
			  1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "cross-host empty path/leading query/query preserved");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(st->paths[1], "/") && str_is(st->hosts[1], "other.example") &&
		 fun_http_test_dns_port_at(0) == 443;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://other.example?sig=abc", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "cross-host empty path/leading query/query preserved");
		return;
	}
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	resp = (HttpResponse){ 0 };
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = ok && r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(st->paths[1], "/?sig=abc");

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://other.example/releases/file.tar.gz?sig=abc&expires=123",
			  1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "cross-host empty path/leading query/query preserved");
		return;
	}
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	resp = (HttpResponse){ 0 };
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = ok && r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(st->paths[1], "/releases/file.tar.gz?sig=abc&expires=123");
	CHECK(ok, "cross-host empty path/leading query/query preserved");
}

static void test_uppercase_https_and_host_case(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	int ok;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "HTTPS://other.example/path", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "uppercase HTTPS and cross-host case preserved");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(fun_http_test_dns_host_at(0), "other.example") &&
		 fun_http_test_dns_port_at(0) == 443 &&
		 str_is(fun_http_test_tls_hostname_at(1), "other.example") &&
		 str_is(st->hosts[1], "other.example") && str_is(st->paths[1], "/path");

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://Other.Example/path", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "uppercase HTTPS and cross-host case preserved");
		return;
	}
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	resp = (HttpResponse){ 0 };
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = ok && r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(fun_http_test_dns_host_at(0), "Other.Example") &&
		 str_is(fun_http_test_tls_hostname_at(1), "Other.Example") &&
		 str_is(st->hosts[1], "Other.Example");
	CHECK(ok, "uppercase HTTPS and cross-host case preserved");
}

static void test_at_and_brackets_in_path_query(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://other.example/releases/a@b/[c]?email=a@b", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "@ and brackets allowed in path/query");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  str_is(st->paths[1], "/releases/a@b/[c]?email=a@b") &&
			  body_is(body, resp.body_length, "final-body"),
		  "@ and brackets allowed in path/query");
}

static void test_host_and_path_boundaries(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	char host255[256];
	char host256[257];
	char loc[2200];
	size_t lp;
	char path2047[2048];
	char path2048[2049];
	int ok;

	for (int i = 0; i < 255; i++)
		host255[i] = 'h';
	host255[255] = '\0';
	for (int i = 0; i < 256; i++)
		host256[i] = 'h';
	host256[256] = '\0';

	lp = 0;
	append_str(loc, &lp, sizeof(loc), "https://");
	append_str(loc, &lp, sizeof(loc), host255);
	append_str(loc, &lp, sizeof(loc), "/path");
	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, loc, 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "boundary host/path lengths");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(fun_http_test_dns_host_at(0), host255) &&
		 fun_http_test_dns_port_at(0) == 443 &&
		 str_is(fun_http_test_tls_hostname_at(1), host255) &&
		 str_is(st->hosts[1], host255) && str_is(st->paths[1], "/path");

	lp = 0;
	append_str(loc, &lp, sizeof(loc), "https://");
	append_str(loc, &lp, sizeof(loc), host256);
	append_str(loc, &lp, sizeof(loc), "/path");
	check_redirect_rejected("256-byte redirect host rejected", loc, 0);

	path2047[0] = '/';
	for (int i = 1; i < 2047; i++)
		path2047[i] = 'p';
	path2047[2047] = '\0';
	lp = 0;
	append_str(loc, &lp, sizeof(loc), "https://other.example");
	append_str(loc, &lp, sizeof(loc), path2047);
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	resp = (HttpResponse){ 0 };
	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, loc, 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "boundary host and path lengths");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	ok = ok && r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 str_is(st->paths[1], path2047) &&
		 str_is(st->hosts[1], "other.example") &&
		 body_is(body, resp.body_length, "final-body");

	path2048[0] = '/';
	for (int i = 1; i < 2048; i++)
		path2048[i] = 'p';
	path2048[2048] = '\0';
	lp = 0;
	append_str(loc, &lp, sizeof(loc), "https://other.example");
	append_str(loc, &lp, sizeof(loc), path2048);
	check_redirect_rejected("2048-byte redirect path rejected", loc, 0);
	CHECK(ok, "boundary host and path lengths");
}

static void test_http_to_https_same_host(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	const char *extra = "X-Test-Extra: secret\r\n";

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://same.example/path", 1, 0, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "HTTP to HTTPS same-host redirect");
		return;
	}
	r = await_local_get(port, "same.example", "/start", 0, extra, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 1 && st->requests == 2 &&
			  body_is(body, resp.body_length, "final-body") &&
			  fun_http_test_dns_call_count() == 1 &&
			  str_is(fun_http_test_dns_host_at(0), "same.example") &&
			  fun_http_test_dns_port_at(0) == 443 &&
			  fun_http_test_tls_hostname_count() == 1 &&
			  str_is(fun_http_test_tls_hostname_at(0), "same.example") &&
			  str_is(st->paths[1], "/path") &&
			  str_is(st->hosts[1], "same.example") && st->tls_used[0] == 0 &&
			  st->tls_used[1] == 1 && st->extras[0] == 1 && st->extras[1] == 0,
		  "HTTP to HTTPS same-host redirect");
}

static void test_http_to_https_cross_host(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://other.example/path", 1, 0, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "HTTP to HTTPS cross-host redirect");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  body_is(body, resp.body_length, "final-body") &&
			  st->requests == 2 && fun_http_test_dns_call_count() == 1 &&
			  str_is(fun_http_test_dns_host_at(0), "other.example") &&
			  fun_http_test_dns_port_at(0) == 443 &&
			  fun_http_test_tls_hostname_count() == 1 &&
			  str_is(fun_http_test_tls_hostname_at(0), "other.example") &&
			  str_is(st->paths[1], "/path") &&
			  str_is(st->hosts[1], "other.example"),
		  "HTTP to HTTPS cross-host redirect");
}

static void test_extra_headers_relative_retained(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	const char *extra = "X-Test-Extra: secret\r\n";

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302, "/ok", 1, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "extra headers retained across relative redirect");
		return;
	}
	r = await_local_get(port, "same.example", "/start", 0, extra, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  st->requests == 2 && st->extras[0] == 1 && st->extras[1] == 1 &&
			  body_is(body, resp.body_length, "final-body"),
		  "extra headers retained across relative redirect");
}

static void test_extra_headers_omitted_after_cross_host(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	const char *extra = "X-Test-Extra: secret\r\n";

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://other.example/path", 2, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "extra headers omitted after cross-host redirect");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 1, extra, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 2 && st->requests == 3 &&
			  body_is(body, resp.body_length, "final-body") &&
			  fun_http_test_dns_call_count() == 1 &&
			  str_is(st->hosts[1], "other.example") &&
			  str_is(st->hosts[2], "other.example") && st->extras[0] == 1 &&
			  st->extras[1] == 0 && st->extras[2] == 0,
		  "extra headers omitted after cross-host redirect");
}

static void test_extra_headers_omitted_after_scheme_change(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;
	const char *extra = "X-Test-Extra: secret\r\n";

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://same.example/path", 2, 0, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "extra headers omitted after HTTP-to-HTTPS redirect");
		return;
	}
	r = await_local_get(port, "same.example", "/start", 0, extra, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.redirects_followed == 2 && st->requests == 3 &&
			  body_is(body, resp.body_length, "final-body") &&
			  fun_http_test_dns_call_count() == 1 &&
			  fun_http_test_tls_hostname_count() == 2 &&
			  str_is(fun_http_test_tls_hostname_at(0), "same.example") &&
			  str_is(fun_http_test_tls_hostname_at(1), "same.example") &&
			  st->extras[0] == 1 && st->extras[1] == 0 && st->extras[2] == 0,
		  "extra headers omitted after HTTP-to-HTTPS redirect");
}

static void test_cross_host_dns_failure(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_REDIRECT_THEN_FINAL, 302,
			  "https://unreachable.example/path", 1, 1, 1);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "cross-host DNS failure propagates");
		return;
	}
	fun_http_test_dns_set_fail(1);
	r = await_local_get(port, "origin.example", "/start", 1, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_DNS_RESOLVE_FAILED &&
			  fun_http_test_dns_call_count() == 1 &&
			  str_is(fun_http_test_dns_host_at(0), "unreachable.example") &&
			  fun_http_test_dns_port_at(0) == 443 && st->requests == 1 &&
			  st->connections == 1,
		  "cross-host DNS failure propagates");
}

static void test_header_block_overflow_keeps_buffer_error(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	AsyncResult r;
	PeerState *st = &g_ps;

	peer_init(st, PEER_RESP_FINAL_ONLY, 302, "bad#loc", 0, 0, 0);
	st->include_location = 1;
	st->big_header_bytes = 9000;
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "header block overflow keeps BUFFER_TOO_SMALL");
		return;
	}
	r = await_local_get(port, "origin.example", "/start", 0, NULL, body,
						sizeof(body), &resp);
	fun_test_peer_stop(peer);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_BUFFER_TOO_SMALL &&
			  fun_http_test_dns_call_count() == 0 && st->requests == 1 &&
			  st->connections == 1,
		  "header block overflow keeps BUFFER_TOO_SMALL");
}

static void test_initial_target_validation(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	char body[64] = { 0 };
	HttpResponse resp = { 0 };
	HttpGet req;
	AsyncResult r;
	PeerState *st = &g_ps;
	char host256[257];
	char path2048[2049];
	char path2047[2048];
	char host_empty[1];
	int ok;

	for (int i = 0; i < 256; i++)
		host256[i] = 'h';
	host256[256] = '\0';
	path2048[0] = '/';
	for (int i = 1; i < 2048; i++)
		path2048[i] = 'x';
	path2048[2048] = '\0';
	path2047[0] = '/';
	for (int i = 1; i < 2047; i++)
		path2047[i] = 'y';
	path2047[2047] = '\0';
	host_empty[0] = '\0';

	peer_init(st, PEER_RESP_FINAL_ONLY, 200, NULL, 0, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "initial target validation");
		return;
	}

	req = (HttpGet){ 0 };
	req.address.family = NETWORK_ADDRESS_IPV4;
	req.address.bytes[0] = 127;
	req.address.bytes[1] = 0;
	req.address.bytes[2] = 0;
	req.address.bytes[3] = 1;
	req.address.port = port;
	req.host = "origin.example";
	req.path = "/";

	r = fun_http_get(NULL, body, sizeof(body), &resp);
	CHECK(r.status == ASYNC_ERROR && r.error.code == ERROR_CODE_NULL_POINTER,
		  "NULL req -> NULL_POINTER");
	r = fun_http_get(&req, body, sizeof(body), NULL);
	CHECK(r.status == ASYNC_ERROR && r.error.code == ERROR_CODE_NULL_POINTER,
		  "NULL out -> NULL_POINTER");

	req.host = NULL;
	r = fun_http_get(&req, body, sizeof(body), &resp);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_INVALID_ARGUMENT,
		  "NULL initial host -> INVALID_ARGUMENT");
	req.host = host_empty;
	r = fun_http_get(&req, body, sizeof(body), &resp);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_INVALID_ARGUMENT,
		  "empty initial host -> INVALID_ARGUMENT");
	req.host = host256;
	r = fun_http_get(&req, body, sizeof(body), &resp);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_INVALID_ARGUMENT,
		  "256-byte initial host -> INVALID_ARGUMENT");

	req.host = "origin.example";
	req.path = host_empty;
	r = fun_http_get(&req, body, sizeof(body), &resp);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_INVALID_ARGUMENT,
		  "empty initial path -> INVALID_ARGUMENT");
	req.path = path2048;
	r = fun_http_get(&req, body, sizeof(body), &resp);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_INVALID_ARGUMENT,
		  "2048-byte initial path -> INVALID_ARGUMENT");

	fun_test_peer_stop(peer);
	CHECK(st->connections == 0 && st->requests == 0,
		  "invalid initial targets attempt no connection");

	peer_init(st, PEER_RESP_FINAL_ONLY, 200, NULL, 0, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "NULL initial path");
		return;
	}
	req.address.port = port;
	req.host = "origin.example";
	req.path = NULL;
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	resp = (HttpResponse){ 0 };
	r = fun_http_get(&req, body, sizeof(body), &resp);
	fun_async_await(&r, 5000);
	fun_test_peer_stop(peer);
	ok = r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 st->requests == 1 && str_is(st->paths[0], "/") &&
		 body_is(body, resp.body_length, "final-body");

	peer_init(st, PEER_RESP_FINAL_ONLY, 200, NULL, 0, 0, 0);
	peer = start_scripted_peer(st, &port);
	if (!peer) {
		CHECK(0, "NULL initial path defaults to / and 2047-byte path accepted");
		return;
	}
	req.address.port = port;
	req.path = path2047;
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	resp = (HttpResponse){ 0 };
	r = fun_http_get(&req, body, sizeof(body), &resp);
	fun_async_await(&r, 5000);
	fun_test_peer_stop(peer);
	ok = ok && r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
		 st->requests == 1 && str_is(st->paths[0], path2047) &&
		 body_is(body, resp.body_length, "final-body");
	CHECK(ok, "NULL initial path defaults to / and 2047-byte path accepted");
}

static void test_redirect_validation_matrix(void)
{
	check_redirect_rejected("present-but-empty Location rejected", "", 0);
	check_redirect_rejected("OWS-only Location rejected", "   \t ", 0);
	check_redirect_rejected("fragment in path rejected",
							"https://other.example/a#frag", 0);
	check_redirect_rejected("fragment in query rejected",
							"https://other.example/p?x=1#frag", 0);
	check_redirect_rejected("fragment in relative path rejected", "/path#frag",
							0);
	check_redirect_rejected("userinfo rejected",
							"https://user@other.example/path", 0);
	check_redirect_rejected("bracketed IPv6 rejected", "https://[::1]/path", 0);
	check_redirect_rejected("brackets in host rejected",
							"https://other[1].example/path", 0);
	check_redirect_rejected("empty authority rejected", "https:///path", 0);
	check_redirect_rejected("invalid host char rejected",
							"https://bad_host.example/path", 0);
	check_redirect_rejected("port zero rejected",
							"https://other.example:0/path", 0);
	check_redirect_rejected("port over 65535 rejected",
							"https://other.example:65536/path", 0);
	check_redirect_rejected("non-digit port rejected",
							"https://other.example:abc/path", 0);
	check_redirect_rejected("too many port digits rejected",
							"https://other.example:123456/path", 0);
	check_redirect_rejected("empty port rejected",
							"https://other.example:/path", 0);
	check_redirect_rejected("unsupported scheme rejected",
							"ftp://other.example/path", 0);
	check_redirect_rejected("malformed scheme rejected",
							"https:/other.example/path", 0);
	check_redirect_rejected("non-slash relative rejected", "next/path", 0);
	check_redirect_rejected("leading query relative rejected", "?q=1", 0);
	check_redirect_rejected("space in absolute path rejected",
							"https://other.example/a b", 0);
	check_redirect_rejected("control in absolute path rejected",
							"https://other.example/a\x01"
							"b",
							0);
	check_redirect_rejected("DEL in absolute path rejected",
							"https://other.example/a\x7f"
							"b",
							0);
	check_redirect_rejected("non-ASCII in absolute query rejected",
							"https://other.example/a?x=\x80", 0);
	check_redirect_rejected("space in relative path rejected",
							"/path with space", 0);
	check_redirect_rejected("control in relative path rejected", "/path\x01",
							0);
	check_redirect_rejected("DEL in relative path rejected", "/path\x7f", 0);
	check_redirect_rejected("non-ASCII in relative path rejected", "/path\x80",
							0);
	check_redirect_rejected("cross-host plain http rejected",
							"http://other.example/path", 0);
	check_redirect_rejected("HTTPS to HTTP downgrade rejected (other host)",
							"http://other.example/path", 1);
	check_redirect_rejected("HTTPS to HTTP downgrade rejected (same host)",
							"http://origin.example/path", 1);
}

/* Timed-out GETs release their state and connection: 17 sequential
 * timeouts against a hold peer, then a GET against the responsive
 * listener still succeeds. */
static void test_timed_out_gets_release_resources(uint16_t live_port)
{
	PeerMode mode = PEER_HOLD;
	TestPeer *peer;
	uint16_t hold_port = 0;
	int i;
	int all_timeout = 1;

	peer = fun_test_peer_start(serve_http, &mode, &hold_port);
	if (!peer) {
		CHECK(0, "peer start");
		return;
	}

	for (i = 0; i < 17; i++) {
		char body[512];
		HttpResponse resp = { 0 };
		HttpGet req = make_local_req(hold_port, "/");
		AsyncResult r;

		fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
		r = fun_http_get(&req, body, sizeof(body), &resp);
		fun_async_await(&r, 100);
		if (!(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_ASYNC_TIMEOUT))
			all_timeout = 0;
	}
	CHECK(all_timeout, "17 timed-out GETs report ASYNC_TIMEOUT");
	{
		char body[512];
		HttpResponse resp = { 0 };
		HttpGet req = make_local_req(live_port, "/ok");
		AsyncResult r;

		fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
		r = fun_http_get(&req, body, sizeof(body), &resp);
		fun_async_await(&r, 5000);
		CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200,
			  "GET succeeds after timed-out GETs");
	}

	fun_test_peer_stop(peer);
}

/* TLS GETs against a hold peer: the handshake never completes and is
 * cancelled while the connect sub-op still owns the pool slot. After 17
 * such timeouts the slot pool must be intact for a plain GET. */
static void test_timed_out_tls_gets_release_slot(uint16_t live_port)
{
	PeerMode mode = PEER_HOLD;
	TestPeer *peer;
	uint16_t hold_port = 0;
	int i;
	int all_timeout = 1;

	fun_http_test_reset();
	fun_http_test_tls_set_stall(1);
	peer = fun_test_peer_start(serve_http, &mode, &hold_port);
	if (!peer) {
		CHECK(0, "peer start");
		return;
	}

	for (i = 0; i < 17; i++) {
		char body[512];
		HttpResponse resp = { 0 };
		HttpGet req = make_local_req(hold_port, "/");
		AsyncResult r;

		req.use_tls = 1;
		req.host = "localhost";
		fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
		r = fun_http_get(&req, body, sizeof(body), &resp);
		fun_async_await(&r, 100);
		if (!(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_ASYNC_TIMEOUT))
			all_timeout = 0;
	}
	fun_http_test_tls_set_stall(0);
	CHECK(all_timeout, "17 timed-out TLS GETs report ASYNC_TIMEOUT");
	{
		char body[512];
		HttpResponse resp = { 0 };
		HttpGet req = make_local_req(live_port, "/ok");
		AsyncResult r;

		fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
		r = fun_http_get(&req, body, sizeof(body), &resp);
		fun_async_await(&r, 5000);
		CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200,
			  "GET succeeds after timed-out TLS GETs");
	}

	fun_test_peer_stop(peer);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	PeerMode mode = PEER_NORMAL;
	TestPeer *peer;
	uint16_t port = 0;
	char body[1024];
	HttpResponse resp;
	int ok;

	peer = fun_test_peer_start(serve_http, &mode, &port);
	if (!peer) {
		fun_console_write_line("FAIL: could not start peer");
		return 1;
	}

	/* Content-Length */
	ok = do_get(port, "/ok", body, sizeof(body), &resp);
	CHECK(ok && resp.status_code == 200 && resp.body_length == 11 &&
			  resp.truncated == 0 &&
			  fun_memory_compare((Memory)body, (Memory) "hello world", 11)
					  .value == 0,
		  "content-length body");

	/* Chunked */
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	ok = do_get(port, "/chunked", body, sizeof(body), &resp);
	CHECK(ok && resp.status_code == 200 && resp.body_length == 11 &&
			  resp.truncated == 0 &&
			  fun_memory_compare((Memory)body, (Memory) "hello world", 11)
					  .value == 0,
		  "chunked body");

	/* Redirect */
	fun_memory_copy((Memory)kZeroBody, (Memory)body, sizeof(body));
	ok = do_get(port, "/redirect", body, sizeof(body), &resp);
	CHECK(ok && resp.status_code == 200 && resp.redirects_followed == 1 &&
			  resp.body_length == 11 &&
			  fun_memory_compare((Memory)body, (Memory) "hello world", 11)
					  .value == 0,
		  "redirect followed");

	/* Truncation */
	{
		char small[20];
		ok = do_get(port, "/large", small, sizeof(small), &resp);
		CHECK(ok && resp.status_code == 200 && resp.truncated == 1 &&
				  resp.body_length == 20 && resp.total_body_length == 100,
			  "truncation reported");
	}

	/* Close/timeout semantics */
	test_close_sized_body_reports_closed();
	test_reset_mid_sized_body_reports_failed();
	test_close_delimited_graceful_completes();
	test_timed_out_gets_release_resources(port);
	test_close_delimited_reset_reports_failed();
	test_timed_out_tls_gets_release_slot(port);

	/* Redirect handling and target validation */
	test_status_followed(301, "301 redirect followed");
	test_status_followed(302, "302 redirect followed");
	test_status_followed(307, "307 redirect followed");
	test_status_followed(308, "308 redirect followed");
	test_status_without_location_final(301,
									   "301 without Location returned final");
	test_status_without_location_final(302,
									   "302 without Location returned final");
	test_status_without_location_final(307,
									   "307 without Location returned final");
	test_status_without_location_final(308,
									   "308 without Location returned final");
	test_no_location_at_limit(301,
							  "301 without Location at limit returned final");
	test_no_location_at_limit(302,
							  "302 without Location at limit returned final");
	test_no_location_at_limit(307,
							  "307 without Location at limit returned final");
	test_no_location_at_limit(308,
							  "308 without Location at limit returned final");
	test_non_redirect_3xx_with_location(
		304, "", "304 with empty Location returned final");
	test_non_redirect_3xx_with_location(
		300, "bad#loc", "300 with malformed Location returned final");
	test_non_redirect_3xx_with_location(
		303, "not-a-location", "303 with malformed Location returned final");
	test_non_redirect_3xx_with_location(
		300, "/next", "300 with valid Location returned final");
	test_non_redirect_3xx_with_location(
		303, "/next", "303 with valid Location returned final");
	test_non_redirect_3xx_with_location(
		304, "/next", "304 with valid Location returned final");
	test_non_redirect_3xx_with_location(
		300, "https://other.example/next",
		"300 with valid absolute Location returned final");
	test_non_redirect_3xx_with_location(
		303, "https://other.example/next",
		"303 with valid absolute Location returned final");
	test_non_redirect_3xx_with_location(
		304, "https://other.example/next",
		"304 with valid absolute Location returned final");
	test_redirect_limit_exhaustion();
	test_redirect_validation_matrix();
	test_same_host_absolute_plain();
	test_same_host_explicit_port_ignored();
	test_same_host_explicit_port_ignored_plain();
	test_mixed_case_same_host_extra_headers();
	test_uppercase_http_same_host();
	test_same_host_empty_path_and_protocol_relative();
	test_cross_host_https_default_port();
	test_cross_host_https_explicit_port();
	test_cross_host_https_explicit_default_port();
	test_cross_host_https_ipv4_literal();
	test_cross_host_https_empty_path_and_query();
	test_uppercase_https_and_host_case();
	test_at_and_brackets_in_path_query();
	test_host_and_path_boundaries();
	test_http_to_https_same_host();
	test_http_to_https_cross_host();
	test_extra_headers_relative_retained();
	test_extra_headers_omitted_after_cross_host();
	test_extra_headers_omitted_after_scheme_change();
	test_cross_host_dns_failure();
	test_header_block_overflow_keeps_buffer_error();
	test_initial_target_validation();

	fun_test_peer_stop(peer);

	if (g_fails) {
		char count[32];
		fun_string_from_int((int64_t)g_fails, 10, count, sizeof(count));
		fun_console_write_line("");
		fun_console_write(count);
		fun_console_write_line(" FAILURE(S)");
		fun_console_flush();
		return 1;
	}
	fun_console_write_line("");
	fun_console_write_line("ALL HTTP TESTS PASSED");
	fun_console_flush();
	return 0;
}
