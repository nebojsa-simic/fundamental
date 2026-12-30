/* Page-size test seam - Linux AMD64. */
#include "test_page_size_seam.h"

#include <fcntl.h>
#include <unistd.h>

#include "../../arch/file/linux-amd64/page_size.h"

#define TEST_AT_NULL 0
#define TEST_AT_PAGESZ 6

uint64_t test_page_size_get(void)
{
	return get_page_size();
}

uint64_t test_page_size_sysconf(void)
{
	unsigned long entries[128];
	int descriptor = open("/proc/self/auxv", O_RDONLY);
	if (descriptor < 0)
		return 0;
	ssize_t count = read(descriptor, entries, sizeof(entries));
	close(descriptor);
	if (count <= 0)
		return 0;

	size_t values = (size_t)count / sizeof(unsigned long);
	for (size_t i = 0; i + 1 < values; i += 2) {
		if (entries[i] == TEST_AT_NULL)
			break;
		if (entries[i] == TEST_AT_PAGESZ && entries[i + 1] > 0)
			return (uint64_t)entries[i + 1];
	}
	return 0;
}
