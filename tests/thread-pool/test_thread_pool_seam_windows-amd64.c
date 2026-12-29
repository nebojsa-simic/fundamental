/* Thread-pool test seam - Windows AMD64. */
#include "test_thread_pool_seam.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static DWORD WINAPI thread_trampoline(LPVOID param)
{
	TestThreadPoolThread *thread = (TestThreadPoolThread *)param;
	thread->entry(thread->argument);
	return 0;
}

void test_thread_pool_sleep_ms(int ms)
{
	Sleep((DWORD)ms);
}

bool test_thread_pool_thread_start(TestThreadPoolThread *thread,
								   void (*entry)(void *), void *argument)
{
	thread->entry = entry;
	thread->argument = argument;
	HANDLE created = CreateThread(NULL, 0, thread_trampoline, thread, 0, NULL);
	if (!created)
		return false;
	thread->handle = (uintptr_t)created;
	return true;
}

void test_thread_pool_thread_join(TestThreadPoolThread *thread)
{
	WaitForSingleObject((HANDLE)thread->handle, INFINITE);
	CloseHandle((HANDLE)thread->handle);
}

void test_thread_pool_increment(volatile int *value)
{
	InterlockedIncrement((LONG volatile *)value);
}
