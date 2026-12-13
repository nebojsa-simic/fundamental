#ifndef TESTS_ERROR_MAP_TESTS_H
#define TESTS_ERROR_MAP_TESTS_H

/*
 * Shared contract between the portable test cases (test.c) and the
 * platform-scoped mapping tests (test_map_<platform>.c). The shared source
 * must not use #ifdef, so each build script compiles exactly one definition
 * of run_error_map_tests().
 */
void error_expect(int condition, const char *name);
void run_error_map_tests(void);

#endif /* TESTS_ERROR_MAP_TESTS_H */