/* Sync test seam - Linux AMD64. */
#define _DEFAULT_SOURCE
#include "test_sync_seam.h"

#include <pthread.h>
#include <unistd.h>

static void *thread_trampoline(void *param)
{
	TestSyncThread *thread = (TestSyncThread *)param;
	thread->entry(thread->argument);
	return NULL;
}

void test_sync_sleep_ms(int ms)
{
	usleep((useconds_t)((unsigned)ms * 1000u));
}

bool test_sync_thread_start(TestSyncThread *thread, void (*entry)(void *),
							void *argument)
{
	thread->entry = entry;
	thread->argument = argument;
	pthread_t created;
	if (pthread_create(&created, NULL, thread_trampoline, thread) != 0)
		return false;
	thread->handle = (uintptr_t)created;
	return true;
}

void test_sync_thread_join(TestSyncThread *thread)
{
	(void)pthread_join((pthread_t)thread->handle, NULL);
}
