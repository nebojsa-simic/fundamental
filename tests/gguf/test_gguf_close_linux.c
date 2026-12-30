/*
 * GGUF close and malformed-input suite - Linux.
 *
 * Builds the model-free malformed suite (test_gguf_malformed.c) plus the mmap
 * close check below into one binary. The Windows script (build-windows-amd64.bat)
 * builds the same malformed suite alongside the model-dependent one.
 *
 * The test crafts a minimal 24-byte GGUF header, maps it through the public
 * API, and checks /proc/self/maps: the file must be mapped while the handle is
 * open and must be gone after fun_gguf_close. A munmap() with a zero length
 * fails silently and leaks the mapping, which only this observation catches.
 */

#include <stdbool.h>
#include <stdint.h>

#include "fundamental/console/console.h"
#include "fundamental/gguf/gguf.h"
#include "fundamental/memory/memory.h"

#include "test_gguf_suites.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

#define SYS_read 0
#define SYS_write 1
#define SYS_open 2
#define SYS_close 3
#define SYS_unlink 87

#define O_RDONLY 0
#define O_WRONLY 1
#define O_CREAT 0100
#define O_EXCL 0200
#define O_NOFOLLOW 0400000

#define TEST_FILE "/tmp/fundamental-gguf-close-test.gguf"
#define MAPS_CHUNK 8192

static int g_failures;

static void expect(bool condition, const char *name)
{
	if (condition) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
	} else {
		fun_console_write("FAIL: ");
		fun_console_write_line(name);
		g_failures++;
	}
}

static inline long syscall1(long n, long a1)
{
	long ret;
	__asm__ __volatile__("syscall"
						 : "=a"(ret)
						 : "a"(n), "D"(a1)
						 : "rcx", "r11", "memory");
	return ret;
}

static inline long syscall3(long n, long a1, long a2, long a3)
{
	long ret;
	__asm__ __volatile__("syscall"
						 : "=a"(ret)
						 : "a"(n), "D"(a1), "S"(a2), "d"(a3)
						 : "rcx", "r11", "memory");
	return ret;
}

static bool contains(const char *haystack, size_t length, const char *needle,
					 size_t needle_length)
{
	if (needle_length == 0 || length < needle_length)
		return false;
	for (size_t i = 0; i + needle_length <= length; i++) {
		size_t j = 0;
		while (j < needle_length && haystack[i + j] == needle[j])
			j++;
		if (j == needle_length)
			return true;
	}
	return false;
}

/*
 * Search /proc/self/maps as a stream so a very large map set cannot truncate
 * the search window. The last needle_length - 1 bytes are carried over so a
 * match spanning two chunks is still found.
 */
static int maps_contains(String path)
{
	static char window[2 * MAPS_CHUNK];
	size_t needle_length = 0;
	while (path[needle_length])
		needle_length++;

	long fd = syscall3(SYS_open, (long)"/proc/self/maps", O_RDONLY, 0);
	if (fd < 0)
		return -1;

	size_t carried = 0;
	for (;;) {
		long n = syscall3(SYS_read, fd, (long)(window + carried),
						  (long)(sizeof(window) - carried));
		if (n < 0) {
			syscall1(SYS_close, fd);
			return -1;
		}
		size_t length = carried + (size_t)n;
		if (contains(window, length, path, needle_length)) {
			syscall1(SYS_close, fd);
			return 1;
		}
		if (n == 0)
			break;
		carried = needle_length - 1;
		if (carried > length)
			carried = length;
		for (size_t i = 0; i < carried; i++)
			window[i] = window[length - carried + i];
	}
	syscall1(SYS_close, fd);
	return 0;
}

static bool write_minimal_gguf(void)
{
	/* magic, version, tensor_count, kv_count - enough for fun_gguf_open. */
	static const char header[24] = {
		'G', 'G', 'U', 'F', 3, 0, 0, 0, 0, 0, 0, 0,
		0,	 0,	  0,   0,	0, 0, 0, 0, 0, 0, 0, 0
	};
	/* Never follow or reuse a leftover path in a shared /tmp. */
	syscall1(SYS_unlink, (long)TEST_FILE);
	long fd = syscall3(SYS_open, (long)TEST_FILE,
					   O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
	if (fd < 0)
		return false;
	long written = syscall3(SYS_write, fd, (long)header, 24);
	syscall1(SYS_close, fd);
	return written == 24;
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	expect(write_minimal_gguf(), "minimal GGUF file written");

	GGufFileHandleResult opened = fun_gguf_open(TEST_FILE);
	expect(fun_error_is_ok(opened.error) && opened.value != NULL,
		   "fun_gguf_open maps a minimal GGUF file");
	if (fun_error_is_error(opened.error) || opened.value == NULL) {
		syscall1(SYS_unlink, (long)TEST_FILE);
		fun_console_flush();
		return 1;
	}

	expect(maps_contains(TEST_FILE) == 1, "open maps the file");

	fun_gguf_close(opened.value);

	expect(maps_contains(TEST_FILE) == 0, "close releases the mapping");

	syscall1(SYS_unlink, (long)TEST_FILE);

	/* Model-free malformed-input coverage shares this Linux binary. */
	g_failures += fun_gguf_run_malformed_tests();

	fun_console_flush();
	return g_failures ? 1 : 0;
}
