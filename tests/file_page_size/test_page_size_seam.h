#ifndef TESTS_FILE_PAGE_SIZE_SEAM_H
#define TESTS_FILE_PAGE_SIZE_SEAM_H

#include <stdint.h>

/*
 * Platform seam for the Linux page-size test. The shared test never includes
 * the arch page_size.h header directly; build-linux-amd64.sh compiles the
 * matching platform unit.
 */
uint64_t test_page_size_get(void);
uint64_t test_page_size_sysconf(void);

#endif /* TESTS_FILE_PAGE_SIZE_SEAM_H */
