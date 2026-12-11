// Freestanding stack-probe regression test.
//
// On Windows x86-64, GCC emits a call to ___chkstk_ms for any function whose
// stack frame is large enough to require probing. A freestanding -nostdlib
// build does not link libgcc, so the library must provide the helper (see
// arch/startup/windows-amd64/windows.c). This test is built freestanding
// WITHOUT -mno-stack-arg-probe so that path is exercised.

#include <stddef.h>

#include "fundamental/console/console.h"

#ifdef FUNDAMENTAL_TEST_STACK_PROBE_ABI
#include "test_stack_probe_abi.h"
#endif

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

static int g_failures;

static void expect(int condition, const char *name)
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

// A volatile frame larger than one page forces the compiler to allocate the
// frame in the prologue (and, on Windows, call ___chkstk_ms) instead of
// optimizing it away. Writing and reading every page proves the frame is
// usable after the probe walk.
__attribute__((noinline)) static int frame_roundtrip(void)
{
	volatile unsigned char frame[12288];
	unsigned char expected[sizeof frame / 1024];
	size_t i;

	for (i = 0; i < sizeof frame; i += 1024) {
		expected[i / 1024] = (unsigned char)(i / 1024 + 1);
		frame[i] = expected[i / 1024];
	}

	for (i = 0; i < sizeof frame; i += 1024) {
		if (frame[i] != expected[i / 1024])
			return 0;
	}

	return 1;
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;

	expect(frame_roundtrip(), "freestanding_multi_page_stack_frame");
#ifdef FUNDAMENTAL_TEST_STACK_PROBE_ABI
	expect(fun_test_stack_probe_abi(), "stack_probe_helper_abi");
#endif

	fun_console_flush();
	return g_failures ? 1 : 0;
}