#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/string/string.h"
#include "fundamental/timing/timing.h"

#define GREEN_CHECK "\033[0;32m\342\234\223\033[0m"

static int g_fails = 0;

void print_test_result(const char *test_name)
{
	fun_console_write(GREEN_CHECK);
	fun_console_write(" ");
	fun_console_write_line(test_name);
}

static void fail_line(const char *msg)
{
	fun_console_write("FAIL: ");
	fun_console_write_line(msg);
	g_fails++;
}

/* -------------------------------------------------------------------------
 * Dummy poll functions for testing
 */

/* Succeeds after 3 polls */
static AsyncStatus test_poll_success(AsyncResult *result)
{
	int *counter = (int *)result->state;
	if (*counter < 3) {
		(*counter)++;
		return ASYNC_PENDING;
	}
	result->status = ASYNC_COMPLETED;
	return ASYNC_COMPLETED;
}

/* Errors immediately */
static AsyncStatus test_poll_error_immediate(AsyncResult *result)
{
	(void)result;
	return ASYNC_ERROR;
}

/* Errors after 2 polls */
static AsyncStatus test_poll_error_after(AsyncResult *result)
{
	int *counter = (int *)result->state;
	if (*counter < 2) {
		(*counter)++;
		return ASYNC_PENDING;
	}
	return ASYNC_ERROR;
}

/* Always stays pending — used for timeout tests */
static AsyncStatus test_poll_always_pending(AsyncResult *result)
{
	(void)result;
	return ASYNC_PENDING;
}

/* Counts poll invocations so tests can assert the wait loop backs off */
static int g_poll_count = 0;

static AsyncStatus test_poll_counting_pending(AsyncResult *result)
{
	(void)result;
	g_poll_count++;
	return ASYNC_PENDING;
}

static AsyncStatus test_poll_counting_immediate(AsyncResult *result)
{
	g_poll_count++;
	result->status = ASYNC_COMPLETED;
	return ASYNC_COMPLETED;
}

/* Counts polls and completes after state[0] pending steps. */
static AsyncStatus test_poll_steps_then_complete(AsyncResult *result)
{
	int *steps = (int *)result->state;
	g_poll_count++;
	if (*steps > 0) {
		(*steps)--;
		return ASYNC_PENDING;
	}
	result->status = ASYNC_COMPLETED;
	return ASYNC_COMPLETED;
}

/* -------------------------------------------------------------------------
 * Cancel-aware poll functions for timeout-cancellation tests
 */

/* Releases its owned resource exactly once when it sees the timeout
 * cancellation marker; otherwise stays pending forever. The resource id
 * is carried in result->state (0x1 or 0x2). */
static int g_cancel_released[2];

static AsyncStatus test_poll_cancel_aware(AsyncResult *result)
{
	if (result->error.code == ERROR_CODE_ASYNC_TIMEOUT) {
		int idx = (result->state == (void *)0x2) ? 1 : 0;
		if (g_cancel_released[idx] == 0)
			g_cancel_released[idx] = 1;
		else
			g_cancel_released[idx] = 999; /* released more than once */
		result->state = (void *)0;
		return ASYNC_ERROR;
	}
	return ASYNC_PENDING;
}

/* Ignores the cancellation marker but "completes" during the final poll;
 * the await must still report ASYNC_TIMEOUT. */
static AsyncStatus test_poll_completes_on_cancel(AsyncResult *result)
{
	if (result->error.code == ERROR_CODE_ASYNC_TIMEOUT)
		return ASYNC_COMPLETED;
	return ASYNC_PENDING;
}

/* -------------------------------------------------------------------------
 * Unit tests for fun_async_await
 */

static void test_fun_async_await_success(void)
{
	int counter = 0;
	AsyncResult result;
	result.poll = test_poll_success;
	result.state = &counter;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	voidResult wr = fun_async_await(&result, -1);
	(void)wr;
	if (!(result.status == ASYNC_COMPLETED)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_success");
}

static void test_fun_async_await_immediate_error(void)
{
	AsyncResult result;
	result.poll = test_poll_error_immediate;
	result.state = NULL;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	voidResult wr = fun_async_await(&result, -1);
	(void)wr;
	if (!(result.status == ASYNC_ERROR)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_immediate_error");
}

static void test_fun_async_await_error_after(void)
{
	int counter = 0;
	AsyncResult result;
	result.poll = test_poll_error_after;
	result.state = &counter;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	voidResult wr = fun_async_await(&result, -1);
	(void)wr;
	if (!(result.status == ASYNC_ERROR)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_error_after");
}

/* timeout_ms=0: single poll on an incomplete op → ERROR_CODE_ASYNC_TIMEOUT */
static void test_fun_async_await_timeout_zero(void)
{
	AsyncResult result;
	result.poll = test_poll_always_pending;
	result.state = NULL;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	voidResult wr = fun_async_await(&result, 0);
	if (wr.error.code == 0) {
		fail_line("ASSERT_ERROR");
		return;
	}
	if (!(wr.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("assertion");
		return;
	}
	if (!(result.status == ASYNC_ERROR)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_timeout_zero");
}

/* timeout_ms>0 that expires → ERROR_CODE_ASYNC_TIMEOUT */
static void test_fun_async_await_timeout_expires(void)
{
	AsyncResult result;
	result.poll = test_poll_always_pending;
	result.state = NULL;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	voidResult wr = fun_async_await(&result, 50);
	if (wr.error.code == 0) {
		fail_line("ASSERT_ERROR");
		return;
	}
	if (!(wr.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("assertion");
		return;
	}
	if (!(result.status == ASYNC_ERROR)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_timeout_expires");
}

/* Timeout cancellation: a cancel-aware poll releases its resource exactly
 * once and the await reports ASYNC_TIMEOUT. */
static void test_fun_async_await_timeout_cancels(void)
{
	AsyncResult result;
	result.poll = test_poll_cancel_aware;
	result.state = (void *)0x1;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;
	g_cancel_released[0] = 0;

	voidResult wr = fun_async_await(&result, 50);
	(void)wr;
	if (!(g_cancel_released[0] == 1)) {
		fail_line("resource released exactly once");
		return;
	}
	if (!(result.status == ASYNC_ERROR)) {
		fail_line("assertion");
		return;
	}
	if (!(result.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_timeout_cancels");
}

/* A poll function that ignores the cancellation marker must still leave
 * the result in the timeout state (deadline status is authoritative). */
static void test_fun_async_await_timeout_authoritative(void)
{
	AsyncResult result;
	result.poll = test_poll_completes_on_cancel;
	result.state = NULL;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	voidResult wr = fun_async_await(&result, 50);
	(void)wr;
	if (!(result.status == ASYNC_ERROR)) {
		fail_line("status must be ASYNC_ERROR");
		return;
	}
	if (!(result.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("error must be ASYNC_TIMEOUT");
		return;
	}
	print_test_result("test_fun_async_await_timeout_authoritative");
}

/* timeout_ms=0 on a pending cancel-aware op also cancels. */
static void test_fun_async_await_timeout_zero_cancels(void)
{
	AsyncResult result;
	result.poll = test_poll_cancel_aware;
	result.state = (void *)0x1;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;
	g_cancel_released[0] = 0;

	voidResult wr = fun_async_await(&result, 0);
	(void)wr;
	if (!(g_cancel_released[0] == 1)) {
		fail_line("resource released exactly once");
		return;
	}
	if (!(result.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_timeout_zero_cancels");
}

/* await_all cancels every still-pending result at the deadline. */
static void test_fun_async_await_all_cancels(void)
{
	AsyncResult result1, result2;
	result1.poll = test_poll_cancel_aware;
	result1.state = (void *)0x1;
	result1.status = ASYNC_PENDING;
	result1.error = ERROR_RESULT_NO_ERROR;

	result2.poll = test_poll_cancel_aware;
	result2.state = (void *)0x2;
	result2.status = ASYNC_PENDING;
	result2.error = ERROR_RESULT_NO_ERROR;

	g_cancel_released[0] = 0;
	g_cancel_released[1] = 0;
	{
		AsyncResult *results[2] = { &result1, &result2 };
		voidResult wr = fun_async_await_all(results, 2, 50);
		(void)wr;
	}
	if (!(g_cancel_released[0] == 1 && g_cancel_released[1] == 1)) {
		fail_line("both resources released once");
		return;
	}
	if (!(result1.error.code == ERROR_CODE_ASYNC_TIMEOUT &&
		  result2.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_all_cancels");
}

/* -------------------------------------------------------------------------
 * Sleep/backoff tests: a pending await must not busy-wait
 */

/* A 50 ms pending wait polls at most ~once per millisecond; the old spin
 * loop polled millions of times. The bound is generous for slow CI and
 * coarse platform timers. */
static void test_fun_async_await_pending_does_not_spin(void)
{
	AsyncResult result;
	result.poll = test_poll_counting_pending;
	result.state = NULL;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	g_poll_count = 0;
	voidResult wr = fun_async_await(&result, 50);
	(void)wr;

	if (!(g_poll_count >= 2 && g_poll_count <= 200)) {
		fail_line("poll count must be bounded for a pending wait");
		return;
	}
	if (!(result.status == ASYNC_ERROR)) {
		fail_line("assertion");
		return;
	}
	if (!(result.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("timeout error expected");
		return;
	}
	print_test_result("test_fun_async_await_pending_does_not_spin");
}

/* An operation completing on the first poll is never delayed by a sleep. */
static void test_fun_async_await_immediate_single_poll(void)
{
	AsyncResult result;
	result.poll = test_poll_counting_immediate;
	result.state = NULL;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	g_poll_count = 0;
	voidResult wr = fun_async_await(&result, 50);
	(void)wr;

	if (!(g_poll_count == 1)) {
		fail_line("immediate completion must poll exactly once");
		return;
	}
	if (!(result.status == ASYNC_COMPLETED)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_immediate_single_poll");
}

/* await_all backs off as well: two pending results for 50 ms stay well under
 * the old tight loop's poll count. */
static void test_fun_async_await_all_does_not_spin(void)
{
	AsyncResult result1, result2;
	result1.poll = test_poll_counting_pending;
	result1.state = NULL;
	result1.status = ASYNC_PENDING;
	result1.error = ERROR_RESULT_NO_ERROR;

	result2.poll = test_poll_counting_pending;
	result2.state = NULL;
	result2.status = ASYNC_PENDING;
	result2.error = ERROR_RESULT_NO_ERROR;

	g_poll_count = 0;
	{
		AsyncResult *results[2] = { &result1, &result2 };
		voidResult wr = fun_async_await_all(results, 2, 50);
		(void)wr;
	}

	if (!(g_poll_count >= 4 && g_poll_count <= 400)) {
		fail_line("await_all poll count must be bounded");
		return;
	}
	if (!(result1.error.code == ERROR_CODE_ASYNC_TIMEOUT &&
		  result2.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("timeout error expected");
		return;
	}
	print_test_result("test_fun_async_await_all_does_not_spin");
}

/* A multi-step operation whose pending polls fit the spin budget completes
 * without a timer delay: three pending polls plus completion = 4 polls. */
static void test_fun_async_await_multistep_within_budget(void)
{
	int steps = 3;
	AsyncResult result;
	result.poll = test_poll_steps_then_complete;
	result.state = &steps;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	g_poll_count = 0;
	uint64_t start_ns = fun_timing_now_ns();
	voidResult wr = fun_async_await(&result, 1000);
	uint64_t elapsed_ms = (fun_timing_now_ns() - start_ns) / 1000000ULL;

	if (!(wr.error.code == ERROR_CODE_NO_ERROR)) {
		fail_line("unexpected await error");
		return;
	}
	if (!(result.status == ASYNC_COMPLETED && g_poll_count == 4)) {
		fail_line("multi-step poll count");
		return;
	}
	if (!(elapsed_ms < 20)) {
		fail_line("multi-step await slept");
		return;
	}
	print_test_result("test_fun_async_await_multistep_within_budget");
}

/* A positive deadline is honored within the sleep/timer granularity: a 50 ms
 * wait returns roughly on time (not hung, not far early). */
static void test_fun_async_await_deadline_bounded(void)
{
	AsyncResult result;
	result.poll = test_poll_counting_pending;
	result.state = NULL;
	result.status = ASYNC_PENDING;
	result.error = ERROR_RESULT_NO_ERROR;

	uint64_t start_ns = fun_timing_now_ns();
	voidResult wr = fun_async_await(&result, 50);
	uint64_t elapsed_ms = (fun_timing_now_ns() - start_ns) / 1000000ULL;

	if (!(wr.error.code == ERROR_CODE_ASYNC_TIMEOUT)) {
		fail_line("timeout error expected");
		return;
	}
	if (!(elapsed_ms >= 40 && elapsed_ms <= 250)) {
		fail_line("deadline overshoot out of bounds");
		return;
	}
	print_test_result("test_fun_async_await_deadline_bounded");
}

/* -------------------------------------------------------------------------
 * Unit tests for fun_async_await_all
 */

static void test_fun_async_await_all_success(void)
{
	int counter1 = 0, counter2 = 0;
	AsyncResult result1, result2;

	result1.poll = test_poll_success;
	result1.state = &counter1;
	result1.status = ASYNC_PENDING;
	result1.error = ERROR_RESULT_NO_ERROR;

	result2.poll = test_poll_success;
	result2.state = &counter2;
	result2.status = ASYNC_PENDING;
	result2.error = ERROR_RESULT_NO_ERROR;

	AsyncResult *results[2] = { &result1, &result2 };
	voidResult wr = fun_async_await_all(results, 2, -1);
	(void)wr;

	if (!(result1.status == ASYNC_COMPLETED)) {
		fail_line("assertion");
		return;
	}
	if (!(result2.status == ASYNC_COMPLETED)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_all_success");
}

static void test_fun_async_await_all_mixed(void)
{
	int counter = 0;
	AsyncResult result1, result2;

	result1.poll = test_poll_success;
	result1.state = &counter;
	result1.status = ASYNC_PENDING;
	result1.error = ERROR_RESULT_NO_ERROR;

	result2.poll = test_poll_error_immediate;
	result2.state = NULL;
	result2.status = ASYNC_PENDING;
	result2.error = ERROR_RESULT_NO_ERROR;

	AsyncResult *results[2] = { &result1, &result2 };
	voidResult wr = fun_async_await_all(results, 2, -1);
	(void)wr;

	if (!(result1.status == ASYNC_COMPLETED)) {
		fail_line("assertion");
		return;
	}
	if (!(result2.status == ASYNC_ERROR)) {
		fail_line("assertion");
		return;
	}
	print_test_result("test_fun_async_await_all_mixed");
}

/* -------------------------------------------------------------------------
 * Unit tests for fun_async_await_result
 */

static void test_fun_async_await_result_success(void)
{
	int counter = 0;
	AsyncResult result = { .poll = test_poll_success,
						   .state = &counter,
						   .status = ASYNC_PENDING,
						   .error = ERROR_RESULT_NO_ERROR };

	ErrorResult e = fun_async_await_result(result, -1);
	/* The poll ran on the by-value copy, so its state advanced. */
	if (fun_error_is_error(e) || counter < 3) {
		fail_line("test_fun_async_await_result_success");
		return;
	}
	print_test_result("test_fun_async_await_result_success");
}

static void test_fun_async_await_result_error(void)
{
	AsyncResult result = { .poll = test_poll_error_immediate,
						   .state = NULL,
						   .status = ASYNC_PENDING,
						   .error = ERROR_RESULT_FILE_EOF };

	ErrorResult e = fun_async_await_result(result, -1);
	if (e.code != ERROR_CODE_FILE_EOF) {
		fail_line("test_fun_async_await_result_error");
		return;
	}
	print_test_result("test_fun_async_await_result_error");
}

static void test_fun_async_await_result_validation_error(void)
{
	/* The shape most constructors return for a rejected argument: no poll. */
	AsyncResult result = { .poll = NULL,
						   .state = NULL,
						   .status = ASYNC_ERROR,
						   .error = ERROR_RESULT_NULL_POINTER };

	ErrorResult e = fun_async_await_result(result, -1);
	if (e.code != ERROR_CODE_NULL_POINTER) {
		fail_line("test_fun_async_await_result_validation_error");
		return;
	}
	print_test_result("test_fun_async_await_result_validation_error");
}

static void test_fun_async_await_result_already_completed(void)
{
	AsyncResult result = { .poll = NULL,
						   .state = NULL,
						   .status = ASYNC_COMPLETED,
						   .error = ERROR_RESULT_NO_ERROR };

	ErrorResult e = fun_async_await_result(result, -1);
	if (fun_error_is_error(e)) {
		fail_line("test_fun_async_await_result_already_completed");
		return;
	}
	print_test_result("test_fun_async_await_result_already_completed");
}

static void test_fun_async_await_result_timeout(void)
{
	AsyncResult result = { .poll = test_poll_always_pending,
						   .state = NULL,
						   .status = ASYNC_PENDING,
						   .error = ERROR_RESULT_NO_ERROR };

	ErrorResult e = fun_async_await_result(result, 0);
	if (e.code != ERROR_CODE_ASYNC_TIMEOUT) {
		fail_line("test_fun_async_await_result_timeout");
		return;
	}
	print_test_result("test_fun_async_await_result_timeout");
}

/* -------------------------------------------------------------------------
 * Main
 */
int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running async module tests:");

	test_fun_async_await_success();
	test_fun_async_await_immediate_error();
	test_fun_async_await_error_after();
	test_fun_async_await_timeout_zero();
	test_fun_async_await_timeout_expires();
	test_fun_async_await_timeout_cancels();
	test_fun_async_await_timeout_authoritative();
	test_fun_async_await_timeout_zero_cancels();
	test_fun_async_await_pending_does_not_spin();
	test_fun_async_await_immediate_single_poll();
	test_fun_async_await_multistep_within_budget();
	test_fun_async_await_deadline_bounded();
	test_fun_async_await_all_does_not_spin();
	test_fun_async_await_all_cancels();
	test_fun_async_await_all_success();
	test_fun_async_await_all_mixed();
	test_fun_async_await_result_success();
	test_fun_async_await_result_error();
	test_fun_async_await_result_validation_error();
	test_fun_async_await_result_already_completed();
	test_fun_async_await_result_timeout();

	fun_console_write_line("");
	if (g_fails == 0) {
		fun_console_write_line("All async module tests passed.");
	} else {
		char msg[64];
		fun_string_from_int((int64_t)g_fails, 10, msg, sizeof(msg));
		fun_console_write("FAILED: ");
		fun_console_write(msg);
		fun_console_write_line(" async module test(s) failed.");
	}
	fun_console_write_line("");
	fun_console_flush();
	return g_fails ? 1 : 0;
}
