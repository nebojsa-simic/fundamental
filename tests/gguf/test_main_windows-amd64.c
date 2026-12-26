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
#include <stdio.h>

#define MODEL_PATH "../../models/openai_gpt-oss-20b-MXFP4.gguf"
#define MODEL_EXPECTED_SIZE 12109565760LL

static bool model_fixture_present(void)
{
	FILE *model = fopen(MODEL_PATH, "rb");
	if (!model)
		return false;
	bool is_fixture = _fseeki64(model, 0, SEEK_END) == 0 &&
					  _ftelli64(model) == MODEL_EXPECTED_SIZE;
	fclose(model);
	return is_fixture;
}

int main(void)
{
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
