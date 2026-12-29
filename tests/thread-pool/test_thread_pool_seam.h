#ifndef TESTS_THREAD_POOL_SEAM_H
#define TESTS_THREAD_POOL_SEAM_H

#include <stdbool.h>
#include <stdint.h>

/*
 * OS thread, sleep and atomic scaffolding for the thread-pool suite. Shared
 * test code contains no platform conditional or OS include.
 */
typedef struct {
	uintptr_t handle;
	void (*entry)(void *);
	void *argument;
} TestThreadPoolThread;

void test_thread_pool_sleep_ms(int ms);
bool test_thread_pool_thread_start(TestThreadPoolThread *thread,
								   void (*entry)(void *), void *argument);
void test_thread_pool_thread_join(TestThreadPoolThread *thread);
void test_thread_pool_increment(volatile int *value);

#endif /* TESTS_THREAD_POOL_SEAM_H */
