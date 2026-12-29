#ifndef TESTS_SYNC_SEAM_H
#define TESTS_SYNC_SEAM_H

#include <stdbool.h>
#include <stdint.h>

/*
 * OS thread and sleep scaffolding for the sync suite. Shared test code
 * contains no platform conditional or pthread/windows include.
 */
typedef struct {
	uintptr_t handle;
	void (*entry)(void *);
	void *argument;
} TestSyncThread;

void test_sync_sleep_ms(int ms);
bool test_sync_thread_start(TestSyncThread *thread, void (*entry)(void *),
							void *argument);
void test_sync_thread_join(TestSyncThread *thread);

#endif /* TESTS_SYNC_SEAM_H */
