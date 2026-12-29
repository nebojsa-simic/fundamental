/* Thread-pool test seam - Linux AMD64. */
#define _DEFAULT_SOURCE
#include "test_thread_pool_seam.h"

#include <pthread.h>
#include <unistd.h>

static void *thread_trampoline(void *param)
{
	TestThreadPoolThread *thread = (TestThreadPoolThread *)param;
	thread->entry(thread->argument);
	return NULL;
}

void test_thread_pool_sleep_ms(int ms)
{
	usleep((useconds_t)((unsigned)ms * 1000u));
}

bool test_thread_pool_thread_start(TestThreadPoolThread *thread,
								   void (*entry)(void *), void *argument)
{
	thread->entry = entry;
	thread->argument = argument;
	pthread_t created;
	if (pthread_create(&created, NULL, thread_trampoline, thread) != 0)
		return false;
	thread->handle = (uintptr_t)created;
	return true;
}

void test_thread_pool_thread_join(TestThreadPoolThread *thread)
{
	(void)pthread_join((pthread_t)thread->handle, NULL);
}

void test_thread_pool_increment(volatile int *value)
{
	__atomic_add_fetch(value, 1, __ATOMIC_RELAXED);
}
