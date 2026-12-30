/* File-exists test seam - Windows AMD64. */
#include "test_file_exists_seam.h"

#include <windows.h>

uint64_t test_file_exists_seam_process_id(void)
{
	return (uint64_t)GetCurrentProcessId();
}
