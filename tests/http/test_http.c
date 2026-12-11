#include <stdio.h>
#include <string.h>

#include "fundamental/http/http.h"
#include "fundamental/network/network.h"

#include "network_peer.h"

static int g_fails = 0;

#define CHECK(cond, name)              \
	do {                               \
		if (!(cond)) {                 \
			printf("FAIL %s\n", name); \
			g_fails++;                 \
		} else {                       \
			printf("ok   %s\n", name); \
		}                              \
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
		if (len >= 4 && memcmp(req + len - 4, "\r\n\r\n", 4) == 0)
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
	char response[2048];
	int resp_len = 0;

	if (mode == PEER_HOLD)
		return; /* keep the connection open, never respond */

	if (read_request_head(conn, req, sizeof(req)) == 0) {
		fun_test_peer_close(conn);
		return;
	}

	/* Parse the path from "GET /path HTTP/1.1". */
	{
		char *sp = strchr(req, ' ');

		if (sp) {
			char *sp2;

			sp++;
			sp2 = strchr(sp, ' ');
			if (sp2)
				*sp2 = '\0';
			path = sp;
		}
	}

	switch (mode) {
	case PEER_SHORT_CLOSE:
		resp_len = snprintf(response, sizeof(response),
							"HTTP/1.1 200 OK\r\nContent-Length: 100\r\n"
							"\r\nshort");
		break;
	case PEER_SHORT_RESET:
		resp_len = snprintf(response, sizeof(response),
							"HTTP/1.1 200 OK\r\nContent-Length: 100\r\n"
							"\r\nshort");
		break;
	case PEER_CLOSE_BODY:
	case PEER_CLOSE_BODY_RESET:
		resp_len = snprintf(response, sizeof(response),
							"HTTP/1.1 200 OK\r\n\r\npartial-no-length");
		break;
	default:
		if (strncmp(path, "/redirect", 9) == 0) {
			resp_len = snprintf(response, sizeof(response),
								"HTTP/1.1 302 Found\r\nLocation: /ok\r\n"
								"Content-Length: 0\r\n\r\n");
		} else if (strncmp(path, "/chunked", 8) == 0) {
			static const char chunked[] =
				"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
				"5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n";

			resp_len = (int)strlen(chunked);
			memcpy(response, chunked, (size_t)resp_len);
		} else if (strncmp(path, "/large", 6) == 0) {
			resp_len = snprintf(response, sizeof(response),
								"HTTP/1.1 200 OK\r\nContent-Length: 100"
								"\r\n\r\n");
			for (int i = 0; i < 100; i++)
				response[resp_len++] = 'A';
		} else {
			const char *body = "hello world";

			resp_len = snprintf(response, sizeof(response),
								"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n"
								"\r\n%s",
								(int)strlen(body), body);
		}
		break;
	}

	fun_test_peer_send(conn, response, (size_t)resp_len);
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

	memset(&req, 0, sizeof(req));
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
	memset(&req, 0, sizeof(req));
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
	memset(body, 0, sizeof(body));
	r = fun_http_get(&req, body, sizeof(body), &resp);
	fun_async_await(&r, 5000);
	CHECK(r.status == ASYNC_ERROR &&
			  r.error.code == ERROR_CODE_NETWORK_CLOSED,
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
	memset(body, 0, sizeof(body));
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
	memset(body, 0, sizeof(body));
	r = fun_http_get(&req, body, sizeof(body), &resp);
	fun_async_await(&r, 5000);
	CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200 &&
			  resp.body_length == 17 &&
			  memcmp(body, "partial-no-length", 17) == 0,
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
	memset(body, 0, sizeof(body));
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

		memset(body, 0, sizeof(body));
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

		memset(body, 0, sizeof(body));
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
		memset(body, 0, sizeof(body));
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

		memset(body, 0, sizeof(body));
		r = fun_http_get(&req, body, sizeof(body), &resp);
		fun_async_await(&r, 5000);
		CHECK(r.status == ASYNC_COMPLETED && resp.status_code == 200,
			  "GET succeeds after timed-out TLS GETs");
	}

	fun_test_peer_stop(peer);
}

int main(void)
{
	PeerMode mode = PEER_NORMAL;
	TestPeer *peer;
	uint16_t port = 0;
	char body[1024];
	HttpResponse resp;
	int ok;

	peer = fun_test_peer_start(serve_http, &mode, &port);
	if (!peer) {
		printf("FAIL: could not start peer\n");
		return 1;
	}

	/* Content-Length */
	ok = do_get(port, "/ok", body, sizeof(body), &resp);
	CHECK(ok && resp.status_code == 200 && resp.body_length == 11 &&
			  resp.truncated == 0 && memcmp(body, "hello world", 11) == 0,
		  "content-length body");

	/* Chunked */
	memset(body, 0, sizeof(body));
	ok = do_get(port, "/chunked", body, sizeof(body), &resp);
	CHECK(ok && resp.status_code == 200 && resp.body_length == 11 &&
			  resp.truncated == 0 && memcmp(body, "hello world", 11) == 0,
		  "chunked body");

	/* Redirect */
	memset(body, 0, sizeof(body));
	ok = do_get(port, "/redirect", body, sizeof(body), &resp);
	CHECK(ok && resp.status_code == 200 && resp.redirects_followed == 1 &&
			  resp.body_length == 11 && memcmp(body, "hello world", 11) == 0,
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
		printf("\n%d FAILURE(S)\n", g_fails);
		return 1;
	}
	printf("\nALL HTTP TESTS PASSED\n");
	return 0;
}
