/*
 * Platform-scoped mapping tests: assert the rows that no portable operation
 * can produce. Built only by build-linux-amd64.sh.
 */
#include "error_map_tests.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "fundamental/async/async.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"

#include "../../arch/file/linux-amd64/file_error.h"

#define FIFO_PATH "/tmp/fundamental_error_taxonomy.fifo"

void run_error_map_tests(void)
{
	error_expect(file_error_from_errno(ARCH_ERRNO_ENOENT, "m").code ==
					 ERROR_CODE_FILE_NOT_FOUND,
				 "map_enoent_is_file_not_found");
	error_expect(file_error_from_errno(ARCH_ERRNO_ENOTDIR, "m").code ==
					 ERROR_CODE_FILE_NOT_FOUND,
				 "map_enotdir_is_file_not_found");
	error_expect(file_error_from_errno(ARCH_ERRNO_EACCES, "m").code ==
					 ERROR_CODE_PERMISSION_DENIED,
				 "map_eacces_is_permission_denied");
	error_expect(file_error_from_errno(ARCH_ERRNO_EISDIR, "m").code ==
					 ERROR_CODE_FILE_NOT_REGULAR,
				 "map_eisdir_is_file_not_regular");
	error_expect(file_error_from_errno(ARCH_ERRNO_ENODEV, "m").code ==
					 ERROR_CODE_FILE_NOT_REGULAR,
				 "map_enodev_is_file_not_regular");
	error_expect(file_error_from_errno(ARCH_ERRNO_ELOOP, "m").code ==
					 ERROR_CODE_PATH_INVALID,
				 "map_eloop_is_path_invalid");
	error_expect(file_error_from_errno(ARCH_ERRNO_ENAMETOOLONG, "m").code ==
					 ERROR_CODE_PATH_TOO_LONG,
				 "map_enametoolong_is_path_too_long");
	error_expect(file_error_from_errno(ARCH_ERRNO_EOVERFLOW, "m").code ==
					 ERROR_CODE_INTEGER_OVERFLOW,
				 "map_eoverflow_is_integer_overflow");
	error_expect(file_io_error_from_errno(ARCH_ERRNO_EBADF, "m").code ==
					 ERROR_CODE_FILE_NOT_OPEN,
				 "map_ebadf_is_file_not_open");
	error_expect(file_io_error_from_errno(ARCH_ERRNO_EISDIR, "m").code ==
					 ERROR_CODE_FILE_NOT_REGULAR,
				 "map_io_eisdir_is_file_not_regular");
	/* An io_uring_setup failure must never be reported as a path error. */
	error_expect(file_io_error_from_errno(ARCH_ERRNO_EINVAL, "m").code ==
					 ERROR_CODE_FILE_IO_FAILED,
				 "map_ring_einval_is_file_io_failed");
	error_expect(file_io_error_from_errno(ARCH_ERRNO_EROFS, "m").code ==
					 ERROR_CODE_PERMISSION_DENIED,
				 "map_io_erofs_is_permission_denied");

	/* A real over-long path reaches the OS and maps to PATH_TOO_LONG. */
	char long_path[400];
	long_path[0] = '.';
	long_path[1] = '/';
	memset(long_path + 2, 'a', 300);
	long_path[302] = '\0';
	Memory long_buffer = fun_memory_allocate(4).value;
	if (long_buffer) {
		Read long_read = { .file_path = long_path,
						   .output = long_buffer,
						   .bytes_to_read = 4,
						   .offset = 0,
						   .mode = FILE_MODE_MMAP };
		AsyncResult long_result = fun_read_file_in_memory(long_read);
		fun_async_await(&long_result, -1);
		error_expect(long_result.error.code == ERROR_CODE_PATH_TOO_LONG,
					 "read_overlong_path_is_path_too_long");
		fun_memory_free(&long_buffer);
	}

	/* A FIFO must be rejected, and O_NONBLOCK keeps the open from parking. */
	remove(FIFO_PATH);
	if (mkfifo(FIFO_PATH, 0644) != 0) {
		error_expect(0, "read_fifo_is_file_not_regular (mkfifo)");
		return;
	}

	Memory buffer = fun_memory_allocate(16).value;
	if (!buffer) {
		error_expect(0, "read_fifo_is_file_not_regular (buffer)");
		remove(FIFO_PATH);
		return;
	}
	Read fifo_read = { .file_path = FIFO_PATH,
					   .output = buffer,
					   .bytes_to_read = 16,
					   .offset = 0,
					   .mode = FILE_MODE_MMAP };
	AsyncResult fifo_result = fun_read_file_in_memory(fifo_read);
	fun_async_await(&fifo_result, -1);
	error_expect(fifo_result.error.code == ERROR_CODE_FILE_NOT_REGULAR,
				 "read_fifo_is_file_not_regular");
	fun_memory_free(&buffer);
	remove(FIFO_PATH);
}