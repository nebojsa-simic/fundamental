#include "fundamental/console/console.h"
#include "fundamental/network/network.h"
#include "fundamental/string/string.h"

#include "network_peer.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

static void print_ok(const char *name)
{
	fun_console_write(GREEN_CHECK);
	fun_console_write(" ");
	fun_console_write_line(name);
}

static int g_failures;

static void fail(const char *msg)
{
	fun_console_write("FAIL: ");
	fun_console_write_line(msg);
	g_failures++;
}

/* ------------------------------------------------------------------
 * Loopback peer behaviours. The implementation is a per-platform test
 * unit (tests/test_peer_<platform>.c); see tests/network_peer.h.
 * ------------------------------------------------------------------ */

static void serve_send8_close(TestPeerConn *conn, void *state)
{
	(void)state;
	fun_test_peer_send(conn, "ABCDEFGH", 8);
	fun_test_peer_close(conn);
}

static void serve_send4_close(TestPeerConn *conn, void *state)
{
	(void)state;
	fun_test_peer_send(conn, "ABCD", 4);
	fun_test_peer_close(conn);
}

static void serve_send4_abort(TestPeerConn *conn, void *state)
{
	(void)state;
	fun_test_peer_send(conn, "ABCD", 4);
	fun_test_peer_abort(conn);
}

/* Drain whatever the client sends (e.g. a ClientHello), then close. */
static void serve_drain_close(TestPeerConn *conn, void *state)
{
	char drain[256];

	(void)state;
	while (fun_test_peer_wait_readable(conn, 300) > 0) {
		if (fun_test_peer_recv(conn, drain, sizeof(drain)) <= 0)
			break;
	}
	fun_test_peer_close(conn);
}

/* Accept and keep the connection open without responding. */
static void serve_hold(TestPeerConn *conn, void *state)
{
	(void)conn;
	(void)state;
}

/* ================================================================
 * 1. test_address_parse
 * ================================================================ */

static void test_address_parse(void)
{
	/* Valid IPv4 */
	{
		NetworkAddressResult r = fun_network_address_parse("127.0.0.1:8080");
		if (r.error.code != 0) {
			fail("check");
			return;
		}
		if (!(r.value.family == NETWORK_ADDRESS_IPV4)) {
			fail("check");
			return;
		}
		if (!(r.value.bytes[0] == 127)) {
			fail("check");
			return;
		}
		if (!(r.value.bytes[1] == 0)) {
			fail("check");
			return;
		}
		if (!(r.value.bytes[2] == 0)) {
			fail("check");
			return;
		}
		if (!(r.value.bytes[3] == 1)) {
			fail("check");
			return;
		}
		if (!(r.value.port == 8080)) {
			fail("check");
			return;
		}
	}

	/* Valid IPv6 */
	{
		NetworkAddressResult r = fun_network_address_parse("[::1]:9000");
		if (r.error.code != 0) {
			fail("check");
			return;
		}
		if (!(r.value.family == NETWORK_ADDRESS_IPV6)) {
			fail("check");
			return;
		}
		if (!(r.value.port == 9000)) {
			fail("check");
			return;
		}
		for (int i = 0; i < 15; i++)
			if (!(r.value.bytes[i] == 0)) {
				fail("check");
				return;
			}
		if (!(r.value.bytes[15] == 1)) {
			fail("check");
			return;
		}
	}

	/* Missing port */
	{
		NetworkAddressResult r = fun_network_address_parse("127.0.0.1");
		if (r.error.code == 0) {
			fail("check");
			return;
		}
	}

	/* Octet > 255 */
	{
		NetworkAddressResult r = fun_network_address_parse("999.0.0.1:80");
		if (r.error.code == 0) {
			fail("check");
			return;
		}
	}

	/* Hostname rejected */
	{
		NetworkAddressResult r = fun_network_address_parse("example.com:80");
		if (r.error.code == 0) {
			fail("check");
			return;
		}
	}

	/* Port > 65535 */
	{
		NetworkAddressResult r = fun_network_address_parse("1.2.3.4:65536");
		if (r.error.code == 0) {
			fail("check");
			return;
		}
	}

	print_ok("test_address_parse");
}

/* ================================================================
 * 2. test_address_format
 * ================================================================ */

static void test_address_format(void)
{
	/* Format IPv4 */
	{
		NetworkAddressResult parse = fun_network_address_parse("10.0.0.1:3000");
		if (parse.error.code != 0) {
			fail("check");
			return;
		}
		char buf[64];
		voidResult fmt =
			fun_network_address_to_string(parse.value, buf, sizeof(buf));
		if (fmt.error.code != 0) {
			fail("check");
			return;
		}
		int ok = 0;
		const char *expected = "10.0.0.1:3000";
		const char *a = buf;
		const char *b = expected;
		while (*a && *b && *a == *b) {
			a++;
			b++;
		}
		ok = (*a == '\0' && *b == '\0');
		if (!ok) {
			fail("check");
			return;
		}
	}

	/* Buffer too small */
	{
		NetworkAddressResult parse =
			fun_network_address_parse("127.0.0.1:8080");
		if (parse.error.code != 0) {
			fail("check");
			return;
		}
		char tiny[5];
		voidResult fmt =
			fun_network_address_to_string(parse.value, tiny, sizeof(tiny));
		if (fmt.error.code == 0) {
			fail("check");
			return;
		}
	}

	print_ok("test_address_format");
}

/* ================================================================
 * 3. test_connect_fails
 *    Connect to 127.0.0.1:1 — expect ASYNC_ERROR
 * ================================================================ */

static void test_connect_fails(void)
{
	NetworkAddressResult ar = fun_network_address_parse("127.0.0.1:1");
	if (ar.error.code != 0) {
		fail("check");
		return;
	}

	TcpNetworkConnection conn = (TcpNetworkConnection)0;
	AsyncResult result = fun_network_tcp_connect(ar.value, &conn);
	fun_async_await(&result, 1000);
	if (!(result.status == ASYNC_ERROR)) {
		fail("check");
		return;
	}

	print_ok("test_connect_fails");
}

/* ================================================================
 * 4. test_tcp_round_trip
 *    Start a loopback server, connect, server sends 8 bytes,
 *    client receive_exact(4) twice.
 * ================================================================ */

static void test_tcp_round_trip(void)
{
	TestPeer *peer;
	uint16_t port = 0;

	peer = fun_test_peer_start(serve_send8_close, NULL, &port);
	if (!peer) {
		fail("peer start");
		return;
	}

	char addr_str[32];
	{
		char *p = addr_str;
		const char *prefix = "127.0.0.1:";
		while (*prefix)
			*p++ = *prefix++;
		char tmp[8];
		int tlen = 0;
		uint16_t pv = port;
		if (pv == 0) {
			tmp[tlen++] = '0';
		} else {
			char rev[8];
			int rlen = 0;
			while (pv > 0) {
				rev[rlen++] = (char)('0' + pv % 10);
				pv /= 10;
			}
			for (int i = rlen - 1; i >= 0; i--)
				tmp[tlen++] = rev[i];
		}
		for (int i = 0; i < tlen; i++)
			*p++ = tmp[i];
		*p = '\0';
	}

	NetworkAddressResult ar = fun_network_address_parse(addr_str);
	if (ar.error.code != 0) {
		fail("check");
		return;
	}

	TcpNetworkConnection conn = (TcpNetworkConnection)0;
	AsyncResult cr = fun_network_tcp_connect(ar.value, &conn);
	fun_async_await(&cr, 3000);
	if (!(cr.status == ASYNC_COMPLETED)) {
		fail("check");
		return;
	}
	if (!(conn != (TcpNetworkConnection)0)) {
		fail("check");
		return;
	}

	char buf1[4];
	NetworkBuffer nb1;
	nb1.data = buf1;
	nb1.length = 0;
	AsyncResult rr1 = fun_network_tcp_receive_exact(conn, &nb1, 4);
	fun_async_await(&rr1, 3000);
	if (!(rr1.status == ASYNC_COMPLETED)) {
		fail("check");
		return;
	}
	if (!(nb1.length == 4)) {
		fail("check");
		return;
	}
	if (!(buf1[0] == 'A')) {
		fail("check");
		return;
	}
	if (!(buf1[1] == 'B')) {
		fail("check");
		return;
	}
	if (!(buf1[2] == 'C')) {
		fail("check");
		return;
	}
	if (!(buf1[3] == 'D')) {
		fail("check");
		return;
	}

	char buf2[4];
	NetworkBuffer nb2;
	nb2.data = buf2;
	nb2.length = 0;
	AsyncResult rr2 = fun_network_tcp_receive_exact(conn, &nb2, 4);
	fun_async_await(&rr2, 3000);
	if (!(rr2.status == ASYNC_COMPLETED)) {
		fail("check");
		return;
	}
	if (!(nb2.length == 4)) {
		fail("check");
		return;
	}
	if (!(buf2[0] == 'E')) {
		fail("check");
		return;
	}
	if (!(buf2[1] == 'F')) {
		fail("check");
		return;
	}
	if (!(buf2[2] == 'G')) {
		fail("check");
		return;
	}
	if (!(buf2[3] == 'H')) {
		fail("check");
		return;
	}

	fun_network_tcp_close(conn);
	fun_test_peer_stop(peer);

	print_ok("test_tcp_round_trip");
}

/* ================================================================
 * 5. test_udp_send
 *    Fire-and-forget UDP to 127.0.0.1:12345 — expect ASYNC_COMPLETED
 * ================================================================ */

static void test_udp_send(void)
{
	NetworkAddressResult ar = fun_network_address_parse("127.0.0.1:12345");
	if (ar.error.code != 0) {
		fail("check");
		return;
	}

	const char *msg = "hello";
	AsyncResult result = fun_network_udp_send(ar.value, msg, 5);
	if (!(result.status == ASYNC_COMPLETED)) {
		fail("check");
		return;
	}

	print_ok("test_udp_send");
}

/* ================================================================
 * 6. test_graceful_close_reports_closed
 *    Server sends 4 bytes then closes gracefully; client asks for
 *    8 — expect ERROR_CODE_NETWORK_CLOSED.
 * ================================================================ */

static NetworkAddress loopback_addr(uint16_t port)
{
	NetworkAddress a;
	a.family = NETWORK_ADDRESS_IPV4;
	for (int i = 0; i < NETWORK_ADDRESS_MAX_BYTES; i++)
		a.bytes[i] = 0;
	a.bytes[0] = 127;
	a.bytes[1] = 0;
	a.bytes[2] = 0;
	a.bytes[3] = 1;
	a.port = port;
	return a;
}

static void test_graceful_close_reports_closed(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	NetworkAddress addr;
	TcpNetworkConnection conn = (TcpNetworkConnection)0;
	AsyncResult cr;
	NetworkBuffer nb;
	char buf[8];
	AsyncResult rr;

	peer = fun_test_peer_start(serve_send4_close, NULL, &port);
	if (!peer) {
		fail("peer start");
		return;
	}
	addr = loopback_addr(port);
	cr = fun_network_tcp_connect(addr, &conn);
	fun_async_await(&cr, 3000);
	if (!(cr.status == ASYNC_COMPLETED)) {
		fail("connect");
		return;
	}

	nb.data = buf;
	nb.length = 0;
	rr = fun_network_tcp_receive_exact(conn, &nb, 8);
	fun_async_await(&rr, 3000);
	if (!(rr.status == ASYNC_ERROR &&
		  rr.error.code == ERROR_CODE_NETWORK_CLOSED)) {
		fail("expected NETWORK_CLOSED");
		return;
	}

	fun_network_tcp_close(conn);
	fun_test_peer_stop(peer);
	print_ok("test_graceful_close_reports_closed");
}

/* ================================================================
 * 7. test_reset_reports_receive_failed
 *    Server sends 4 bytes then aborts; client asks for 8 — expect
 *    ERROR_CODE_NETWORK_RECEIVE_FAILED.
 * ================================================================ */

static void test_reset_reports_receive_failed(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	NetworkAddress addr;
	TcpNetworkConnection conn = (TcpNetworkConnection)0;
	AsyncResult cr;
	NetworkBuffer nb;
	char buf[8];
	AsyncResult rr;

	peer = fun_test_peer_start(serve_send4_abort, NULL, &port);
	if (!peer) {
		fail("peer start");
		return;
	}
	addr = loopback_addr(port);
	cr = fun_network_tcp_connect(addr, &conn);
	fun_async_await(&cr, 3000);
	if (!(cr.status == ASYNC_COMPLETED)) {
		fail("connect");
		return;
	}

	nb.data = buf;
	nb.length = 0;
	rr = fun_network_tcp_receive_exact(conn, &nb, 8);
	fun_async_await(&rr, 3000);
	if (!(rr.status == ASYNC_ERROR &&
		  rr.error.code == ERROR_CODE_NETWORK_RECEIVE_FAILED)) {
		fail("expected NETWORK_RECEIVE_FAILED");
		return;
	}

	fun_network_tcp_close(conn);
	fun_test_peer_stop(peer);
	print_ok("test_reset_reports_receive_failed");
}

/* ================================================================
 * 8. test_tls_handshake_close_reports_closed
 *    Server accepts, reads the ClientHello, then closes gracefully.
 *    fun_network_tls_connect must fail with ERROR_CODE_NETWORK_CLOSED.
 * ================================================================ */

static void test_tls_handshake_close_reports_closed(void)
{
	TestPeer *peer;
	uint16_t port = 0;
	NetworkAddress addr;
	TcpNetworkConnection conn = (TcpNetworkConnection)0;
	AsyncResult cr;

	peer = fun_test_peer_start(serve_drain_close, NULL, &port);
	if (!peer) {
		fail("peer start");
		return;
	}
	addr = loopback_addr(port);
	cr = fun_network_tls_connect(addr, "localhost", &conn);
	fun_async_await(&cr, 8000);
	fun_test_peer_stop(peer);

	if (!(cr.status == ASYNC_ERROR &&
		  cr.error.code == ERROR_CODE_NETWORK_CLOSED)) {
		fail("expected NETWORK_CLOSED");
		return;
	}

	print_ok("test_tls_handshake_close_reports_closed");
}

/* ================================================================
 * 9. test_timeout_cancels_releases_slot
 *    17 TLS connects to a server that accepts but never completes the
 *    handshake, each with a short timeout. Every attempt must report
 *    ASYNC_TIMEOUT and release its slot; a later plain connect to a
 *    responsive server must succeed.
 * ================================================================ */

static void test_timeout_cancels_releases_slot(void)
{
	TestPeer *hold_peer;
	TestPeer *live_peer;
	uint16_t hold_port = 0;
	uint16_t live_port = 0;
	NetworkAddress hold_addr;
	NetworkAddress live_addr;
	int loop_ok = 1;

	hold_peer = fun_test_peer_start(serve_hold, NULL, &hold_port);
	live_peer = fun_test_peer_start(serve_hold, NULL, &live_port);
	if (!hold_peer || !live_peer) {
		fail("peer start");
		fun_test_peer_stop(hold_peer);
		fun_test_peer_stop(live_peer);
		return;
	}
	hold_addr = loopback_addr(hold_port);
	live_addr = loopback_addr(live_port);

	for (int i = 0; i < 17; i++) {
		TcpNetworkConnection conn = (TcpNetworkConnection)0;
		AsyncResult cr = fun_network_tls_connect(hold_addr, "localhost", &conn);
		fun_async_await(&cr, 100);
		if (!(cr.status == ASYNC_ERROR &&
			  cr.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
			fail("expected ASYNC_TIMEOUT on hold server");
			loop_ok = 0;
			break;
		}
	}

	fun_test_peer_stop(hold_peer);

	if (loop_ok) {
		TcpNetworkConnection conn = (TcpNetworkConnection)0;
		AsyncResult cr = fun_network_tcp_connect(live_addr, &conn);
		fun_async_await(&cr, 3000);
		if (!(cr.status == ASYNC_COMPLETED)) {
			fail("pool exhausted after cancelled connects");
			loop_ok = 0;
		} else {
			fun_network_tcp_close(conn);
		}
	}
	fun_test_peer_stop(live_peer);

	if (loop_ok)
		print_ok("test_timeout_cancels_releases_slot");
}

/* ================================================================
 * 10. test_tls_upgrade_cancel_keeps_connection
 *     A cancelled TLS upgrade must not release the caller-owned
 *     connection: the socket stays usable for plaintext send.
 * ================================================================ */

static void test_tls_upgrade_cancel_keeps_connection(void)
{
	TestPeer *peer;
	uint16_t hold_port = 0;
	NetworkAddress hold_addr;
	TcpNetworkConnection conn = (TcpNetworkConnection)0;
	int ok = 1;

	peer = fun_test_peer_start(serve_hold, NULL, &hold_port);
	if (!peer) {
		fail("peer start");
		return;
	}
	hold_addr = loopback_addr(hold_port);

	{
		AsyncResult cr = fun_network_tcp_connect(hold_addr, &conn);
		fun_async_await(&cr, 3000);
		if (!(cr.status == ASYNC_COMPLETED)) {
			fail("connect to hold server");
			ok = 0;
		}
	}

	if (ok) {
		AsyncResult ur = fun_network_tls_upgrade(conn, "localhost");
		fun_async_await(&ur, 100);
		if (!(ur.status == ASYNC_ERROR &&
			  ur.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
			fail("expected ASYNC_TIMEOUT on tls upgrade");
			ok = 0;
		}
	}

	if (ok) {
		AsyncResult sr = fun_network_tcp_send(conn, "x", 1);
		fun_async_await(&sr, 2000);
		if (!(sr.status == ASYNC_COMPLETED)) {
			fail("send after cancelled upgrade");
			ok = 0;
		}
	}

	if (conn != (TcpNetworkConnection)0)
		fun_network_tcp_close(conn);

	fun_test_peer_stop(peer);

	if (ok)
		print_ok("test_tls_upgrade_cancel_keeps_connection");
}

/* ================================================================
 * 11. test_tls_upgrade_failure_keeps_connection
 *     A failed upgrade runs on a caller-owned connection. Its cleanup
 *     must leave the slot to the caller: the caller can acquire another
 *     connection (which may reuse the slot in the pre-fix code), close
 *     the stale handle, and the new connection must still work.
 * ================================================================ */

static void test_tls_upgrade_failure_keeps_connection(void)
{
	TestPeer *peer, *live;
	uint16_t port = 0, live_port = 0;
	NetworkAddress addr, live_addr;
	TcpNetworkConnection conn = (TcpNetworkConnection)0;
	TcpNetworkConnection later = (TcpNetworkConnection)0;
	int ok = 1;

	peer = fun_test_peer_start(serve_drain_close, NULL, &port);
	live = fun_test_peer_start(serve_send8_close, NULL, &live_port);
	if (!peer || !live) {
		fail("peer start");
		if (peer)
			fun_test_peer_stop(peer);
		if (live)
			fun_test_peer_stop(live);
		return;
	}
	addr = loopback_addr(port);
	live_addr = loopback_addr(live_port);

	{
		AsyncResult cr = fun_network_tcp_connect(addr, &conn);
		fun_async_await(&cr, 3000);
		if (!(cr.status == ASYNC_COMPLETED)) {
			fail("connect to draining peer");
			ok = 0;
		}
	}

	if (ok) {
		AsyncResult ur = fun_network_tls_upgrade(conn, "localhost");
		fun_async_await(&ur, 8000);
		if (!(ur.status == ASYNC_ERROR &&
			  ur.error.code == ERROR_CODE_NETWORK_CLOSED)) {
			fail("expected NETWORK_CLOSED on tls upgrade");
			ok = 0;
		}
	}

	/* Acquire another connection while the failed one is still held: with
	 * the pre-fix unconditional release, the failed slot is free here and
	 * gets reused for `later`. */
	if (ok) {
		AsyncResult cr = fun_network_tcp_connect(live_addr, &later);
		fun_async_await(&cr, 3000);
		if (!(cr.status == ASYNC_COMPLETED && later != conn)) {
			fail("connect after failed upgrade");
			ok = 0;
		}
	}

	/* Closing the stale handle must not close the reused slot. */
	if (conn != (TcpNetworkConnection)0) {
		fun_network_tcp_close(conn);
		conn = (TcpNetworkConnection)0;
	}

	if (ok) {
		char buf[8];
		NetworkBuffer nb;
		nb.data = buf;
		nb.length = 0;
		AsyncResult rr = fun_network_tcp_receive_exact(later, &nb, 8);
		fun_async_await(&rr, 3000);
		if (!(rr.status == ASYNC_COMPLETED && nb.length == 8)) {
			fail("new connection broken after stale close");
			ok = 0;
		}
	}

	if (later != (TcpNetworkConnection)0)
		fun_network_tcp_close(later);
	fun_test_peer_stop(live);
	fun_test_peer_stop(peer);

	if (ok)
		print_ok("test_tls_upgrade_failure_keeps_connection");
}

/* ================================================================
 * main
 * ================================================================ */

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	test_address_parse();
	test_address_format();
	test_connect_fails();
	test_tcp_round_trip();
	test_udp_send();
	test_graceful_close_reports_closed();
	test_reset_reports_receive_failed();
	test_tls_handshake_close_reports_closed();
	test_timeout_cancels_releases_slot();
	test_tls_upgrade_cancel_keeps_connection();
	test_tls_upgrade_failure_keeps_connection();

	fun_console_write_line("");
	if (g_failures == 0) {
		fun_console_write_line("All network module tests passed.");
	} else {
		char msg[64];
		fun_string_from_int((int64_t)g_failures, 10, msg, sizeof(msg));
		fun_console_write("FAILED: ");
		fun_console_write(msg);
		fun_console_write_line(" network module test(s) failed.");
	}
	return g_failures ? 1 : 0;
}
