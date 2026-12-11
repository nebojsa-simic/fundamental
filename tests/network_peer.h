#ifndef NETWORK_PEER_H
#define NETWORK_PEER_H

#include <stddef.h>
#include <stdint.h>

/*
 * Test-only loopback TCP peer.
 *
 * The implementation is a per-platform unit (tests/test_peer_<platform>.c)
 * selected by the test build scripts; it is not part of the vendored
 * library. Shared test code uses these functions so it contains no socket,
 * thread or platform includes.
 *
 * A peer owns a listener on an ephemeral 127.0.0.1 port and a background
 * accept thread. For every accepted connection it calls the serve
 * callback. The callback runs on the accept thread and may read, send,
 * close or abort the connection; returning without closing keeps the
 * connection open (the "hold" behaviour) until the peer is stopped.
 */

/* Opaque per-connection handle passed to the serve callback. */
typedef struct TestPeerConn TestPeerConn;

/* Opaque peer handle. */
typedef struct TestPeer TestPeer;

/* Runs on the peer's accept thread for one accepted connection. */
typedef void (*TestPeerServe)(TestPeerConn *conn, void *state);

/*
 * Start a loopback peer. Returns NULL on failure. On success *out_port is
 * the bound port.
 */
TestPeer *fun_test_peer_start(TestPeerServe serve, void *state,
							  uint16_t *out_port);

/* Stop the accept thread and close the listener and every open connection. */
void fun_test_peer_stop(TestPeer *peer);

/* Block until conn is readable or timeout_ms elapses; returns > 0 when
 * readable, 0 on timeout, < 0 on error. */
int fun_test_peer_wait_readable(TestPeerConn *conn, int timeout_ms);

/* Receive up to cap bytes. Returns bytes read, 0 on orderly close, < 0 on
 * error or receive timeout. */
int fun_test_peer_recv(TestPeerConn *conn, void *buffer, size_t cap);

/* Send exactly len bytes. Returns 0 on success, < 0 on error. */
int fun_test_peer_send(TestPeerConn *conn, const void *data, size_t len);

/* Close the connection gracefully (FIN). */
void fun_test_peer_close(TestPeerConn *conn);

/* Abort the connection (RST via SO_LINGER 0). */
void fun_test_peer_abort(TestPeerConn *conn);

#endif /* NETWORK_PEER_H */