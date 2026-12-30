#pragma once
#include "fundamental/file/file.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Test-only platform services behind a portable interface. The shared test.c
 * contains no OS calls; each build script compiles exactly one implementation.
 */

/* Outcome of a case whose fixture may be unavailable on this platform. */
typedef enum {
	TEST_CASE_SKIP = -1, /* the platform/filesystem cannot provide the case */
	TEST_CASE_FAIL = 0, /* the case ran and the behaviour was wrong */
	TEST_CASE_PASS = 1, /* the case ran and the behaviour was correct */
} TestCaseOutcome;

/*
 * Shared UTF-8 fixture-path storage for the suite and both platform seams.
 * Windows worst case: GetTempPathW plus the generated 11-character fixture
 * leaf render at most 259 wide content units (MAX_PATH 260 including NUL); at
 * most 3 UTF-8 bytes per wide unit gives 777 bytes, plus the NUL terminator =
 * 778 bytes total. That exact worst-case bound is
 * TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY; the shared capacity 1024 leaves
 * headroom.
 */
#define TEST_PLATFORM_FIXTURE_PATH_CAPACITY 1024
#define TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY 778

/* Create `link_path` pointing at `target_path`. */
bool test_platform_create_symlink(const char *target_path,
								  const char *link_path);

/* Create a FIFO at `path` (Windows: always false, no filesystem FIFOs). */
bool test_platform_create_fifo(const char *path);

/*
 * Run two positioned reads of `length` bytes at `offset_a` / `offset_b` on one
 * open handle from two threads, copying each result into `buffer_a` /
 * `buffer_b`. Returns false when the fixture cannot be created; *failures
 * counts per-thread failures (allocation/await/error).
 */
bool test_platform_concurrent_reads(const char *path, FileMode mode,
									uint64_t offset_a, uint64_t offset_b,
									size_t length, char *buffer_a,
									char *buffer_b, int *failures);

/*
 * True when another writer can open `path` for writing while the test holds a
 * handle on it (Windows: shared access; Linux: always true).
 */
bool test_platform_second_writer_opens(const char *path);

/* True when `path` can be renamed while the test holds a handle on it. */
bool test_platform_rename_while_open(const char *path,
									 const char *renamed_path);

/*
 * Move the process to a fixture directory so a run leaves the source tree
 * clean (and, on Linux, so a DrvFS checkout can still provide symlinks and
 * FIFOs). Fills `path_out` with the directory used. Called once before any
 * test.
 */
void test_platform_fixture_dir(char *path_out, size_t capacity);

/* True when the fixture directory Path rendering preserves its drive or UNC
 * root prefix (Windows drive-qualified/UNC temp paths; always true for POSIX
 * root paths). */
bool test_platform_fixture_path_drive_preserved(void);

/* Remove the per-run fixture directory (best effort). Called at the end. */
void test_platform_cleanup_fixtures(void);

/*
 * Self-contained long non-ASCII fixture-path boundary probe.
 *
 * Clears path_out when capacity > 0. Returns TEST_CASE_FAIL when capacity <
 * TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY (778) before any environment check
 * (so capacities such as 512 or 128 fail there with no control directory
 * created).
 *
 * Preconditions: obtain the platform temp root and prove a short-ASCII path
 * works through the library path primitives:
 *   - Windows: create, round-trip and remove a short-ASCII control directory
 *     directly under the temp root; then build the long non-ASCII root
 *     directly under the temp root as temp_root\ + repeat U+3042 +
 *     process-id text, choosing the smallest repeat whose rendered root path
 *     is >=128 UTF-8 bytes with non-ASCII while the root content stays within
 *     the legacy directory budget (<=247 wide content units) and the fixture
 *     child fits the MAX_PATH wide conversion.
 *   - Linux: mkdtemp a unique base under /tmp, then create, round-trip and
 *     remove a short-ASCII control child via fun_path_from_cstr,
 *     fun_filesystem_create_directory, fun_path_to_string and
 *     fun_filesystem_remove_directory; create the long non-ASCII root under
 *     that base.
 *
 * FAIL-versus-SKIP rule: only environment precondition failures clean up and
 * return TEST_CASE_SKIP - temp root unavailable, short-ASCII control
 * create/round-trip/remove failure, or on Windows no repeat count fitting the
 * legacy directory budget. Internal path build, join or numeric formatting
 * failures return TEST_CASE_FAIL even during precondition setup. After the
 * preconditions pass, the probe creates the fixture child through the seam's
 * shared fixture-child helper, asserts BOTH the long root and fixture child
 * rendered paths are >=128 UTF-8 bytes with non-ASCII bytes, and treats any
 * failure to parse, create or round-trip either path, any rendering mismatch,
 * capacity rejection/truncation or failed assertion as TEST_CASE_FAIL. On
 * success the rendered fixture path is copied into path_out (length <
 * capacity) and TEST_CASE_PASS is returned. Every exit path removes its
 * fixture child, long root, remaining control and (Linux) base directory in
 * reverse order without touching cwd or the active fixture directory.
 */
TestCaseOutcome test_platform_fixture_long_path_probe(char *path_out,
													  size_t capacity);

/*
 * Read from a target the platform cannot size: open it, make 4 bytes available,
 * ask for 16 and require ASYNC_COMPLETED with got == 4 (not FILE_EOF).
 */
TestCaseOutcome test_platform_unknown_size_read(const char *scratch_path);

/* Write through a handle for a non-regular target; require FILE_IO_FAILED. */
TestCaseOutcome test_platform_write_non_regular(const char *scratch_path);

/* Open a permission-denied file. */
TestCaseOutcome test_platform_open_permission_denied(const char *scratch_path);

/*
 * Cancel a ring read that has no data to finish, then verify the operation is
 * released and the handle still closes (and, on Windows, that a close before
 * the drain refuses and succeeds after it).
 */
TestCaseOutcome test_platform_cancelled_ring_close(const char *scratch_path);