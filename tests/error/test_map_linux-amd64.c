/*
 * Platform-scoped mapping tests: assert the rows that no portable operation
 * can produce. Built only by build-linux-amd64.sh.
 */
#include "error_map_tests.h"

#include <sys/stat.h>
#include <unistd.h>

#include "fundamental/async/async.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "../../arch/file/linux-amd64/file_error.h"
#include "../../arch/memory/linux-amd64/memory_error.h"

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

	error_expect(ARCH_MEM_ERRNO_ENOMEM == 12 && ARCH_MEM_ERRNO_EINVAL == 22 &&
					 ARCH_MEM_ERRNO_EOVERFLOW == 75,
				 "map_memory_errno_constants_match_linux_x86_64");

	ErrorResult mem_enomem =
		memory_error_from_errno(ARCH_MEM_ERRNO_ENOMEM, "m");
	error_expect(mem_enomem.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
					 mem_enomem.message != NULL &&
					 fun_string_compare(mem_enomem.message, "m") == 0,
				 "map_enomem_is_memory_allocation_failed");
	ErrorResult mem_einval =
		memory_error_from_errno(ARCH_MEM_ERRNO_EINVAL, "m");
	error_expect(mem_einval.code == ERROR_CODE_INVALID_ARGUMENT &&
					 mem_einval.message != NULL &&
					 fun_string_compare(mem_einval.message, "m") == 0,
				 "map_einval_is_invalid_argument");
	ErrorResult mem_eoverflow =
		memory_error_from_errno(ARCH_MEM_ERRNO_EOVERFLOW, "m");
	error_expect(mem_eoverflow.code == ERROR_CODE_INTEGER_OVERFLOW &&
					 mem_eoverflow.message != NULL &&
					 fun_string_compare(mem_eoverflow.message, "m") == 0,
				 "map_memory_eoverflow_is_integer_overflow");
	ErrorResult mem_other = memory_error_from_errno(1, "m");
	error_expect(mem_other.code == ERROR_CODE_MEMORY_OPERATION_FAILED &&
					 mem_other.message != NULL &&
					 fun_string_compare(mem_other.message, "m") == 0,
				 "map_memory_unknown_is_memory_operation_failed");

	/* A real over-long path reaches the OS and maps to PATH_TOO_LONG. */
	char long_path[400];
	long_path[0] = '.';
	long_path[1] = '/';
	for (int i = 0; i < 300; i++)
		long_path[2 + i] = 'a';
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
	unlink(FIFO_PATH);
	if (mkfifo(FIFO_PATH, 0644) != 0) {
		error_expect(0, "read_fifo_is_file_not_regular (mkfifo)");
		return;
	}

	Memory buffer = fun_memory_allocate(16).value;
	if (!buffer) {
		error_expect(0, "read_fifo_is_file_not_regular (buffer)");
		unlink(FIFO_PATH);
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
	unlink(FIFO_PATH);
}