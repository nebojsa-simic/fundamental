/* Page-size test seam - Linux AMD64. */
#include "test_page_size_seam.h"

#include <unistd.h>

#include "../../arch/file/linux-amd64/page_size.h"

uint64_t test_page_size_get(void)
{
	return get_page_size();
}

uint64_t test_page_size_sysconf(void)
{
	long size = sysconf(_SC_PAGESIZE);
	return (size > 0) ? (uint64_t)size : 0;
}
