/* Sync test seam - Windows AMD64. */
#include "test_sync_seam.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static DWORD WINAPI thread_trampoline(LPVOID param)
{
	TestSyncThread *thread = (TestSyncThread *)param;
	thread->entry(thread->argument);
	return 0;
}

void test_sync_sleep_ms(int ms)
{
	Sleep((DWORD)ms);
}

bool test_sync_thread_start(TestSyncThread *thread, void (*entry)(void *),
							void *argument)
{
	thread->entry = entry;
	thread->argument = argument;
	HANDLE created = CreateThread(NULL, 0, thread_trampoline, thread, 0, NULL);
	if (!created)
		return false;
	thread->handle = (uintptr_t)created;
	return true;
}

void test_sync_thread_join(TestSyncThread *thread)
{
	WaitForSingleObject((HANDLE)thread->handle, INFINITE);
	CloseHandle((HANDLE)thread->handle);
}
