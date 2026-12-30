#include "fundamental/console/console.h"
#include "fundamental/http/http.h"
#include "fundamental/memory/memory.h"
#include "fundamental/network/network.h"
#include "fundamental/string/string.h"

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
