#include "fundamental/console/console.h"
#include "fundamental/sync/sync.h"

#include "test_sync_seam.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"
#define RED_CROSS "\033[0;31m\u2717\033[0m"

void print_test_result(const char *test_name)
{
	fun_console_write(GREEN_CHECK);
	fun_console_write(" ");
	fun_console_write_line(test_name);
}

/* ---- Mutex create and destroy ---- */

void test_mutex_create_destroy()
{
	Mutex m = NULL;
	voidResult r = fun_mutex_create(&m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}
	if (!(m != NULL)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}

	r = fun_mutex_destroy(m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	print_test_result(__func__);
}

void test_mutex_create_null_output()
{
	voidResult r = fun_mutex_create(NULL);
	if (r.error.code == 0) {
		fun_console_write_line("FAIL: ASSERT_ERROR");
		return;
	}
	print_test_result(__func__);
}

void test_mutex_destroy_null()
{
	voidResult r = fun_mutex_destroy(NULL);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}
	print_test_result(__func__);
}

void test_mutex_lock_unlock()
{
	Mutex m = NULL;
	voidResult r = fun_mutex_create(&m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	r = fun_mutex_lock(m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	r = fun_mutex_unlock(m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	r = fun_mutex_destroy(m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	print_test_result(__func__);
}

/* ---- Mutex blocking test (requires thread) ---- */

typedef struct {
	Mutex mutex;
	volatile int locked;
	volatile int done;
} MutexBlockData;

static void mutex_block_thread(void *param)
{
	MutexBlockData *d = (MutexBlockData *)param;
	fun_mutex_lock(d->mutex);
	d->locked = 1;
	fun_mutex_unlock(d->mutex);
	d->done = 1;
}

void test_mutex_lock_blocks_another_thread()
{
	Mutex m = NULL;
	voidResult r = fun_mutex_create(&m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	MutexBlockData data = { m, 0, 0 };

	fun_mutex_lock(m);

	TestSyncThread thread;
	test_sync_thread_start(&thread, mutex_block_thread, &data);

	/* Give thread time to block on the mutex */
	test_sync_sleep_ms(100);

	/* Thread should be blocked, not yet locked */
	if (!(data.locked == 0)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}

	fun_mutex_unlock(m);

	/* Wait for thread to finish */
	test_sync_thread_join(&thread);

	if (!(data.locked == 1)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}
	if (!(data.done == 1)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}

	fun_mutex_destroy(m);
	print_test_result(__func__);
}

/* ---- CondVar create and destroy ---- */

void test_condvar_create_destroy()
{
	CondVar cv = NULL;
	voidResult r = fun_condvar_create(&cv);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}
	if (!(cv != NULL)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}

	r = fun_condvar_destroy(cv);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	print_test_result(__func__);
}

void test_condvar_create_null_output()
{
	voidResult r = fun_condvar_create(NULL);
	if (r.error.code == 0) {
		fun_console_write_line("FAIL: ASSERT_ERROR");
		return;
	}
	print_test_result(__func__);
}

/* ---- CondVar wait/signal (requires thread) ---- */

typedef struct {
	Mutex mutex;
	CondVar cv;
	volatile int ready;
	volatile int woken;
} CondVarSignalData;

static void condvar_wait_thread(void *param)
{
	CondVarSignalData *d = (CondVarSignalData *)param;
	fun_mutex_lock(d->mutex);
	d->ready = 1;
	fun_condvar_wait(d->cv, d->mutex);
	d->woken = 1;
	fun_mutex_unlock(d->mutex);
}

void test_condvar_wait_signal()
{
	Mutex m = NULL;
	CondVar cv = NULL;
	voidResult r = fun_mutex_create(&m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}
	r = fun_condvar_create(&cv);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	CondVarSignalData data = { m, cv, 0, 0 };

	TestSyncThread thread;
	test_sync_thread_start(&thread, condvar_wait_thread, &data);

	/* Wait for thread to be ready and blocked on condvar */
	test_sync_sleep_ms(100);

	if (!(data.ready == 1)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}
	if (!(data.woken == 0)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}

	fun_mutex_lock(m);
	fun_condvar_signal(cv);
	fun_mutex_unlock(m);

	/* Wait for thread to wake */
	test_sync_sleep_ms(100);

	if (!(data.woken == 1)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}

	test_sync_thread_join(&thread);

	fun_condvar_destroy(cv);
	fun_mutex_destroy(m);
	print_test_result(__func__);
}

/* ---- CondVar broadcast (requires multiple threads) ---- */

typedef struct {
	Mutex mutex;
	CondVar cv;
	volatile int ready_count;
	volatile int woken_count;
	int total_threads;
} CondVarBroadcastData;

static void condvar_broadcast_thread(void *param)
{
	CondVarBroadcastData *d = (CondVarBroadcastData *)param;
	fun_mutex_lock(d->mutex);
	d->ready_count++;
	fun_condvar_wait(d->cv, d->mutex);
	d->woken_count++;
	fun_mutex_unlock(d->mutex);
}

void test_condvar_broadcast()
{
	Mutex m = NULL;
	CondVar cv = NULL;
	voidResult r = fun_mutex_create(&m);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}
	r = fun_condvar_create(&cv);
	if (r.error.code != 0) {
		fun_console_write_line("FAIL: ASSERT_NO_ERROR");
		return;
	}

	CondVarBroadcastData data = { m, cv, 0, 0, 3 };

	TestSyncThread threads[3];
	for (int i = 0; i < 3; i++) {
		test_sync_thread_start(&threads[i], condvar_broadcast_thread, &data);
	}

	/* Wait for all threads to be blocked */
	test_sync_sleep_ms(200);

	if (!(data.ready_count == 3)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}
	if (!(data.woken_count == 0)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}

	fun_mutex_lock(m);
	fun_condvar_broadcast(cv);
	fun_mutex_unlock(m);

	/* Wait for all threads to wake */
	test_sync_sleep_ms(100);

	if (!(data.woken_count == 3)) {
		fun_console_write_line("FAIL: assertion");
		return;
	}

	for (int i = 0; i < 3; i++) {
		test_sync_thread_join(&threads[i]);
	}

	fun_condvar_destroy(cv);
	fun_mutex_destroy(m);
	print_test_result(__func__);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("");
	fun_console_write_line("--- Sync Module Tests ---");

	test_mutex_create_destroy();
	test_mutex_create_null_output();
	test_mutex_destroy_null();
	test_mutex_lock_unlock();
	test_mutex_lock_blocks_another_thread();
	test_condvar_create_destroy();
	test_condvar_create_null_output();
	test_condvar_wait_signal();
	test_condvar_broadcast();

	fun_console_write_line("");
	fun_console_write_line("All sync tests passed.");
	return 0;
}
