/*
 * GGUF test main for Windows AMD64.
 *
 * Runs the model-free malformed-input suite first, then the model-dependent
 * suite when the GPT-OSS fixture is present under models/. The model is not
 * distributed with the repository, so its absence (or a wrong-sized
 * placeholder) is a skip, not a failure.
 */

#include "fundamental/console/console.h"

#include "test_gguf_suites.h"

#include <stdbool.h>
#include <windows.h>

#define MODEL_PATH "../../models/openai_gpt-oss-20b-MXFP4.gguf"
#define MODEL_EXPECTED_SIZE 12109565760LL

static bool model_fixture_present(void)
{
	WIN32_FILE_ATTRIBUTE_DATA info;
	if (!GetFileAttributesExA(MODEL_PATH, GetFileExInfoStandard, &info))
		return false;
	LARGE_INTEGER size;
	size.HighPart = (LONG)info.nFileSizeHigh;
	size.LowPart = info.nFileSizeLow;
	return size.QuadPart == MODEL_EXPECTED_SIZE;
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	int failures = fun_gguf_run_malformed_tests();

	if (model_fixture_present()) {
		failures += fun_gguf_run_model_tests();
	} else {
		fun_console_write_line(
			"SKIP: GPT-OSS model fixture not present, model suite not run");
	}

	fun_console_flush();
	return failures ? 1 : 0;
}
