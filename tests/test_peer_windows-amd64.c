/*
 * Test-only loopback TCP peer - Windows AMD64.
 *
 * Lives directly under tests/ (test scaffolding, not vendored into the
 * library) and is compiled only by the tests/http and tests/network build
 * scripts. The portable interface is tests/network_peer.h; shared
 * test code contains no platform guards, socket types or thread calls.
 */

#include "network_peer.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#include <string.h>

#define PEER_MAX 4
#define PEER_MAX_CONNS 64
#define PEER_RECV_TIMEOUT_MS 500

struct TestPeerConn {
	SOCKET fd;
	struct TestPeer *peer;
	int open;
	int used;
};

struct TestPeer {
	SOCKET listener;
	HANDLE thread;
	volatile LONG stop;
	int running;
	TestPeerServe serve;
	void *state;
	struct TestPeerConn conns[PEER_MAX_CONNS];
};

static struct TestPeer g_peers[PEER_MAX];

static void wsa_start(void)
{
	static int started;
	WSADATA wd;

	if (!started) {
		WSAStartup(MAKEWORD(2, 2), &wd);
		started = 1;
	}
}

static DWORD WINAPI peer_thread(LPVOID p)
{
	struct TestPeer *peer = (struct TestPeer *)p;

	while (!peer->stop) {
		fd_set rfds;
		struct timeval tv;
		SOCKET c;
		LONG rcvtimeo = PEER_RECV_TIMEOUT_MS;
		struct TestPeerConn *slot = NULL;
		int rc;
		int i;

		FD_ZERO(&rfds);
		FD_SET(peer->listener, &rfds);
		tv.tv_sec = 0;
		tv.tv_usec = 100 * 1000;
		rc = select(0, &rfds, NULL, NULL, &tv);
		if (rc <= 0)
			continue;
		c = accept(peer->listener, NULL, NULL);
		if (c == INVALID_SOCKET)
			continue;
		for (i = 0; i < PEER_MAX_CONNS; i++) {
			if (!peer->conns[i].used) {
				slot = &peer->conns[i];
				break;
			}
		}
		if (!slot) {
			closesocket(c);
			continue;
		}
		/* Bound the blocking reads so the accept thread always returns
		 * to the loop (and to fun_test_peer_stop). */
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char *)&rcvtimeo,
				   sizeof(rcvtimeo));
		slot->fd = c;
		slot->peer = peer;
		slot->open = 1;
		slot->used = 1;
		peer->serve(slot, peer->state);
	}
	return 0;
}

TestPeer *fun_test_peer_start(TestPeerServe serve, void *state,
							  uint16_t *out_port)
{
	struct TestPeer *peer = NULL;
	struct sockaddr_in addr;
	int len = (int)sizeof(addr);
	int i;

	wsa_start();
	for (i = 0; i < PEER_MAX; i++) {
		if (!g_peers[i].running) {
			peer = &g_peers[i];
			break;
		}
	}
	if (!peer)
		return NULL;
	memset(peer, 0, sizeof(*peer));
	peer->listener = INVALID_SOCKET;
	peer->serve = serve;
	peer->state = state;
	peer->listener = socket(AF_INET, SOCK_STREAM, 0);
	if (peer->listener == INVALID_SOCKET)
		return NULL;
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	addr.sin_port = 0;
	if (bind(peer->listener, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
		listen(peer->listener, 16) != 0 ||
		getsockname(peer->listener, (struct sockaddr *)&addr, &len) != 0) {
		closesocket(peer->listener);
		return NULL;
	}
	peer->thread = CreateThread(NULL, 0, peer_thread, peer, 0, NULL);
	if (!peer->thread) {
		closesocket(peer->listener);
		return NULL;
	}
	peer->running = 1;
	if (out_port)
		*out_port = ntohs(addr.sin_port);
	return peer;
}

void fun_test_peer_stop(TestPeer *peer)
{
	int i;

	if (!peer || !peer->running)
		return;
	peer->stop = 1;
	/* The serve callbacks are bounded by the 500 ms receive timeout, so
	 * this should always succeed. If it does not, leave the peer marked
	 * running: closing its sockets or reusing the slot while the thread
	 * still runs would be a use-after-close. */
	if (WaitForSingleObject(peer->thread, 5000) != WAIT_OBJECT_0)
		return;
	CloseHandle(peer->thread);
	for (i = 0; i < PEER_MAX_CONNS; i++) {
		if (peer->conns[i].open)
			closesocket(peer->conns[i].fd);
		peer->conns[i].open = 0;
		peer->conns[i].used = 0;
	}
	closesocket(peer->listener);
	peer->listener = INVALID_SOCKET;
	peer->running = 0;
}

int fun_test_peer_wait_readable(TestPeerConn *conn, int timeout_ms)
{
	fd_set rfds;
	struct timeval tv;

	if (!conn || !conn->open)
		return -1;
	FD_ZERO(&rfds);
	FD_SET(conn->fd, &rfds);
	tv.tv_sec = timeout_ms / 1000;
	tv.tv_usec = (timeout_ms % 1000) * 1000;
	return select(0, &rfds, NULL, NULL, &tv);
}

int fun_test_peer_recv(TestPeerConn *conn, void *buffer, size_t cap)
{
	if (!conn || !conn->open)
		return -1;
	return recv(conn->fd, (char *)buffer, (int)cap, 0);
}

int fun_test_peer_send(TestPeerConn *conn, const void *data, size_t len)
{
	size_t sent = 0;

	if (!conn || !conn->open)
		return -1;
	while (sent < len) {
		int r = send(conn->fd, (const char *)data + sent,
					 (int)(len - sent), 0);
		if (r <= 0)
			return -1;
		sent += (size_t)r;
	}
	return 0;
}

void fun_test_peer_close(TestPeerConn *conn)
{
	if (!conn || !conn->open)
		return;
	closesocket(conn->fd);
	conn->open = 0;
	conn->used = 0;
}

void fun_test_peer_abort(TestPeerConn *conn)
{
	struct linger lg;

	if (!conn || !conn->open)
		return;
	lg.l_onoff = 1;
	lg.l_linger = 0;
	setsockopt(conn->fd, SOL_SOCKET, SO_LINGER, (const char *)&lg,
			   sizeof(lg));
	closesocket(conn->fd);
	conn->open = 0;
	conn->used = 0;
}