/* File-exists test seam - Linux AMD64. */
#include "test_file_exists_seam.h"

#include <unistd.h>

uint64_t test_file_exists_seam_process_id(void)
{
	return (uint64_t)getpid();
}
