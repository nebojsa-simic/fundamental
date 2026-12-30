#ifndef TESTS_FILE_EXISTS_SEAM_H
#define TESTS_FILE_EXISTS_SEAM_H

#include <stdint.h>

/*
 * Platform seam for the file_exists suite: process id used to build unique
 * per-run fixture directory names. Implemented once per platform by
 * test_file_exists_seam_<platform>-amd64.c.
 */
uint64_t test_file_exists_seam_process_id(void);

#endif /* TESTS_FILE_EXISTS_SEAM_H */
