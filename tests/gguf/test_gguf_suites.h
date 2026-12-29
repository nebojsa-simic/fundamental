#ifndef TEST_GGUF_SUITES_H
#define TEST_GGUF_SUITES_H

/*
 * Test-only entry points shared by the platform test mains in this directory.
 * Each returns the number of failed checks (0 means success).
 *
 * - fun_gguf_run_malformed_tests: crafts fixtures on disk through the
 *   platform fixture seam, so it needs no model file and runs on every
 *   platform.
 * - fun_gguf_run_model_tests: exercises a real GPT-OSS model under models/,
 *   so it is only run when that fixture exists.
 */
int fun_gguf_run_malformed_tests(void);
int fun_gguf_run_model_tests(void);

#endif /* TEST_GGUF_SUITES_H */
