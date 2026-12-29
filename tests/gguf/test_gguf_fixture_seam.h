#ifndef TESTS_GGUF_FIXTURE_SEAM_H
#define TESTS_GGUF_FIXTURE_SEAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Temp fixture create/delete for the GGUF malformed-input suite. Native
 * non-truncating create and deletion live in the platform units; the shared
 * source contains no OS include or file-creation call.
 */
bool test_gguf_write_fixture(const char *path, const uint8_t *data,
							 size_t length);
void test_gguf_remove_fixture(const char *path);

#endif /* TESTS_GGUF_FIXTURE_SEAM_H */
