/*
 * GGUF test main for Windows AMD64.
 *
 * Runs the model-free malformed-input suite first, then the model-dependent
 * suite when the GPT-OSS fixture is present under models/. The model is not
 * distributed with the repository, so its absence is a skip, not a failure.
 */

#include "fundamental/console/console.h"

#include "test_gguf_suites.h"

#include <stdio.h>

#define MODEL_PATH "../../models/openai_gpt-oss-20b-MXFP4.gguf"

int main(void)
{
	int failures = fun_gguf_run_malformed_tests();

	FILE *model = fopen(MODEL_PATH, "rb");
	if (model) {
		fclose(model);
		failures += fun_gguf_run_model_tests();
	} else {
		fun_console_write_line(
			"SKIP: model fixture not present, model suite not run");
	}

	fun_console_flush();
	return failures ? 1 : 0;
}
