/*
 * Platform-scoped mapping tests: assert the rows that no portable operation
 * can produce. Built only by build-windows-amd64.bat.
 */
#include "error_map_tests.h"

#include <windows.h>

#include "fundamental/async/async.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "../../arch/file/windows-amd64/file_error.h"
#include "../../arch/memory/windows-amd64/memory_error.h"

void run_error_map_tests(void)
{
	error_expect(file_error_from_win32(ERROR_FILE_NOT_FOUND, "m").code ==
					 ERROR_CODE_FILE_NOT_FOUND,
				 "map_file_not_found_is_file_not_found");
	error_expect(file_error_from_win32(ERROR_PATH_NOT_FOUND, "m").code ==
					 ERROR_CODE_FILE_NOT_FOUND,
				 "map_path_not_found_is_file_not_found");
	error_expect(file_error_from_win32(ERROR_ACCESS_DENIED, "m").code ==
					 ERROR_CODE_PERMISSION_DENIED,
				 "map_access_denied_is_permission_denied");
	error_expect(file_error_from_win32(ERROR_DIRECTORY, "m").code ==
					 ERROR_CODE_FILE_NOT_REGULAR,
				 "map_error_directory_is_file_not_regular");
	error_expect(file_error_from_win32(ERROR_FILENAME_EXCED_RANGE, "m").code ==
					 ERROR_CODE_PATH_TOO_LONG,
				 "map_filename_exced_range_is_path_too_long");
	error_expect(file_error_from_win32(ERROR_HANDLE_EOF, "m").code ==
					 ERROR_CODE_FILE_EOF,
				 "map_handle_eof_is_file_eof");
	error_expect(file_error_from_win32(ERROR_INVALID_HANDLE, "m").code ==
					 ERROR_CODE_FILE_NOT_OPEN,
				 "map_invalid_handle_is_file_not_open");
	error_expect(file_error_from_win32(ERROR_DISK_FULL, "m").code ==
					 ERROR_CODE_FILE_IO_FAILED,
				 "map_disk_full_is_file_io_failed");
	/* Operations on an open handle never produce path codes. */
	error_expect(file_io_error_from_win32(ERROR_PATH_NOT_FOUND, "m").code ==
					 ERROR_CODE_FILE_IO_FAILED,
				 "map_operation_path_code_is_file_io_failed");
	error_expect(file_io_error_from_win32(ERROR_WRITE_PROTECT, "m").code ==
					 ERROR_CODE_PERMISSION_DENIED,
				 "map_io_write_protect_is_permission_denied");

	error_expect(file_error_from_hresult(S_OK, "m").code == ERROR_CODE_NO_ERROR,
				 "map_hresult_ok_is_no_error");
	error_expect(
		file_error_from_hresult(HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE), "m")
				.code == ERROR_CODE_FILE_NOT_OPEN,
		"map_hresult_win32_is_unwrapped");
	error_expect(file_error_from_hresult(E_FAIL, "m").code ==
					 ERROR_CODE_FILE_IO_FAILED,
				 "map_hresult_foreign_facility_is_file_io_failed");

	ErrorResult mem_not_enough =
		memory_error_from_win32(ERROR_NOT_ENOUGH_MEMORY, "m");
	error_expect(mem_not_enough.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
					 mem_not_enough.message != NULL &&
					 fun_string_compare(mem_not_enough.message, "m") == 0,
				 "map_not_enough_memory_is_memory_allocation_failed");
	ErrorResult mem_out_of_memory =
		memory_error_from_win32(ERROR_OUTOFMEMORY, "m");
	error_expect(mem_out_of_memory.code ==
						 ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
					 mem_out_of_memory.message != NULL &&
					 fun_string_compare(mem_out_of_memory.message, "m") == 0,
				 "map_outofmemory_is_memory_allocation_failed");
	ErrorResult mem_invalid =
		memory_error_from_win32(ERROR_INVALID_PARAMETER, "m");
	error_expect(mem_invalid.code == ERROR_CODE_INVALID_ARGUMENT &&
					 mem_invalid.message != NULL &&
					 fun_string_compare(mem_invalid.message, "m") == 0,
				 "map_invalid_parameter_is_invalid_argument");
	ErrorResult mem_overflow =
		memory_error_from_win32(ERROR_ARITHMETIC_OVERFLOW, "m");
	error_expect(mem_overflow.code == ERROR_CODE_INTEGER_OVERFLOW &&
					 mem_overflow.message != NULL &&
					 fun_string_compare(mem_overflow.message, "m") == 0,
				 "map_arithmetic_overflow_is_integer_overflow");
	ErrorResult mem_other = memory_error_from_win32(ERROR_ACCESS_DENIED, "m");
	error_expect(mem_other.code == ERROR_CODE_MEMORY_OPERATION_FAILED &&
					 mem_other.message != NULL &&
					 fun_string_compare(mem_other.message, "m") == 0,
				 "map_memory_unknown_is_memory_operation_failed");

	/*
	 * Documented Windows behaviour: the path is converted into a fixed
	 * wchar_t[MAX_PATH] buffer, so an over-long path fails before CreateFileW
	 * and reports a generic I/O failure rather than PATH_TOO_LONG.
	 */
	char long_path[400];
	long_path[0] = '.';
	long_path[1] = '\\';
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
		error_expect(long_result.error.code == ERROR_CODE_FILE_IO_FAILED,
					 "read_overlong_path_is_file_io_failed");
		fun_memory_free(&long_buffer);
	}
}