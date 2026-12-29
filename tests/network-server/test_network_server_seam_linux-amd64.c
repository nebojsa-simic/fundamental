/* Network-server test seam - Linux AMD64. */
#define _DEFAULT_SOURCE
#include "test_network_server_seam.h"

#include "fundamental/async/async.h"

#include <pthread.h>
#include <unistd.h>

static void *server_thread(void *param)
{
	TestServerThreadData *data = (TestServerThreadData *)param;
	fun_async_await(data->server, -1);
	data->running = 0;
	return NULL;
}

void test_server_sleep_ms(int ms)
{
	usleep((useconds_t)((unsigned)ms * 1000u));
}

bool test_server_thread_start(TestServerThread *thread,
							  TestServerThreadData *data)
{
	pthread_t created;
	if (pthread_create(&created, NULL, server_thread, data) != 0)
		return false;
	thread->handle = (uintptr_t)created;
	return true;
}

void test_server_thread_join(TestServerThread *thread)
{
	(void)pthread_join((pthread_t)thread->handle, NULL);
}
