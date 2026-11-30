#include <stdio.h>
#include <string.h>

#include "fundamental/http/http.h"
#include "fundamental/network/network.h"
#include "fundamental/network/server.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif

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

#ifdef _WIN32
static void sleep_ms(int ms)
{
	Sleep(ms);
}
#else
static void sleep_ms(int ms)
{
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
	nanosleep(&ts, NULL);
}
#endif

typedef struct {
	AsyncResult *server;
} SrvData;

#ifdef _WIN32
static DWORD WINAPI server_thread(LPVOID p)
#else
static void *server_thread(void *p)
#endif
{
	SrvData *d = (SrvData *)p;
	fun_async_await(d->server, -1);
#ifdef _WIN32
	return 0;
#else
	return NULL;
#endif
}

/* ------------------------------------------------------------------
 * In-process HTTP test server: serves canned responses keyed by path.
 * ------------------------------------------------------------------ */
static void server_listener(TcpNetworkConnection conn, Memory state)
{
	char req[1024];
	size_t rlen = 0;
	const char *path = "/";
	char response[2048];
	int resp_len = 0;
	(void)state;

	/* Read the request head (up to and including \r\n\r\n). */
	for (;;) {
		char b;
		NetworkBuffer nb = { &b, 1 };
		AsyncResult rr = fun_network_tcp_receive_exact(conn, &nb, 1);
		fun_async_await(&rr, 5000);
		if (rr.status != ASYNC_COMPLETED)
			break;
		if (rlen < sizeof(req) - 1)
			req[rlen++] = b;
		if (rlen >= 4 && req[rlen - 4] == '\r' && req[rlen - 3] == '\n' &&
			req[rlen - 2] == '\r' && req[rlen - 1] == '\n')
			break;
	}
	req[rlen] = '\0';

	/* Parse the path from "GET /path HTTP/1.1". */
	{
		char *sp = strchr(req, ' ');
		if (sp) {
			sp++;
			char *sp2 = strchr(sp, ' ');
			if (sp2)
				*sp2 = '\0';
			path = sp;
		}
	}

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
							"HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n");
		for (int i = 0; i < 100; i++)
			response[resp_len++] = 'A';
	} else {
		const char *body = "hello world";
		resp_len = snprintf(response, sizeof(response),
							"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n%s",
							(int)strlen(body), body);
	}

	{
		AsyncResult sr = fun_network_tcp_send(conn, response, (size_t)resp_len);
		fun_async_await(&sr, 5000);
	}
	fun_network_tcp_close(conn);
}

static NetworkServerConfig start_server(uint16_t *out_port, AsyncResult *srv)
{
	NetworkAddressResult ar = fun_network_address_parse("127.0.0.1:0");
	NetworkServerConfig c = NULL;
	voidResult r;

	if (fun_error_is_error(ar.error))
		return NULL;
	r = fun_network_tcp_server_config(ar.value, (Memory)0, &c);
	if (fun_error_is_error(r.error))
		return NULL;
	*srv = fun_network_tcp_listen(c, server_listener);
	r = fun_network_server_get_port(c, out_port);
	if (fun_error_is_error(r.error))
		return NULL;
	return c;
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

int main(void)
{
	uint16_t port = 0;
	AsyncResult srv;
	NetworkServerConfig cfg;
	SrvData sd;
	char body[1024];
	HttpResponse resp;
	int ok;

#ifdef _WIN32
	HANDLE th;
#else
	pthread_t th;
#endif

	cfg = start_server(&port, &srv);
	if (!cfg) {
		printf("FAIL: could not start server\n");
		return 1;
	}
	sd.server = &srv;
#ifdef _WIN32
	th = CreateThread(NULL, 0, server_thread, &sd, 0, NULL);
#else
	pthread_create(&th, NULL, server_thread, &sd);
#endif
	sleep_ms(150);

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

	fun_network_server_stop(cfg);
#ifdef _WIN32
	WaitForSingleObject(th, 5000);
	CloseHandle(th);
#else
	pthread_join(th, NULL);
#endif
	fun_network_server_config_free(cfg);

	if (g_fails) {
		printf("\n%d FAILURE(S)\n", g_fails);
		return 1;
	}
	printf("\nALL HTTP TESTS PASSED\n");
	return 0;
}