#ifndef TESTS_NETWORK_SERVER_SEAM_H
#define TESTS_NETWORK_SERVER_SEAM_H

#include <stdbool.h>
#include <stdint.h>

#include "fundamental/async/async.h"

/*
 * OS thread/sleep scaffolding for the network-server suite. Shared test code
 * contains no platform conditional or thread/time include.
 */
typedef struct {
	AsyncResult *server;
	volatile int running;
} TestServerThreadData;

typedef struct {
	uintptr_t handle;
} TestServerThread;

void test_server_sleep_ms(int ms);
bool test_server_thread_start(TestServerThread *thread,
							  TestServerThreadData *data);
void test_server_thread_join(TestServerThread *thread);

#endif /* TESTS_NETWORK_SERVER_SEAM_H */
