/* Network-server test seam - Windows AMD64. */
#include "test_network_server_seam.h"

#include "fundamental/async/async.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static DWORD WINAPI server_thread(LPVOID param)
{
	TestServerThreadData *data = (TestServerThreadData *)param;
	fun_async_await(data->server, -1);
	data->running = 0;
	return 0;
}

void test_server_sleep_ms(int ms)
{
	Sleep((DWORD)ms);
}

bool test_server_thread_start(TestServerThread *thread,
							  TestServerThreadData *data)
{
	HANDLE created = CreateThread(NULL, 0, server_thread, data, 0, NULL);
	if (!created)
		return false;
	thread->handle = (uintptr_t)created;
	return true;
}

void test_server_thread_join(TestServerThread *thread)
{
	WaitForSingleObject((HANDLE)thread->handle, 5000);
	CloseHandle((HANDLE)thread->handle);
}
