# Error Module Specification

## Purpose 
Error handling module provides standardized result types to represent success and error conditions across library components.

## Requirements 

### Requirement: Standard Result Types
The error module SHALL provide standardized ErrorResult type with code and message fields.

#### Scenario: Create error with code and message
- **WHEN** fun_error_result(code, message) is called with specific parameters
- **THEN** function returns ErrorResult with provided code and message

### Requirement: Common Error Codes
The error module SHALL define standard error code constants.

#### Scenario: Access no error code
- **WHEN** ERROR_CODE_NO_ERROR is referenced
- **THEN** constant equals 0

#### Scenario: Access null pointer error code  
- **WHEN** ERROR_CODE_NULL_POINTER is referenced
- **THEN** constant equals 1

### Requirement: Error Check Functions
The error module SHALL provide functions to determine error states.

#### Scenario: Check error state
- **WHEN** fun_error_is_error(error) is called with error code != 0
- **THEN** function returns true
- **WHEN** fun_error_is_error(error) is called with error code == 0
- **THEN** function returns false

#### Scenario: Check OK state  
- **WHEN** fun_error_is_ok(error) is called with error code == 0
- **THEN** function returns true
- **WHEN** fun_error_is_ok(error) is called with error code != 0
- **THEN** function returns false

### Requirement: Result Type Generics  
The error module SHALL provide macro to create typed result types that include both values and errors.

#### Scenario: Use result type macro
- **WHEN** DEFINE_RESULT_TYPE(int) is used
- **THEN** intResult type is created containing int value and ErrorResult
- **AND** value and error can be accessed separately

### Requirement: File Error Codes

The error module SHALL define codes for file-oriented failures:
`ERROR_CODE_FILE_NOT_FOUND` (16), `ERROR_CODE_FILE_NOT_REGULAR` (17),
`ERROR_CODE_FILE_EOF` (18), `ERROR_CODE_FILE_IO_FAILED` (19) and
`ERROR_CODE_FILE_NOT_OPEN` (20), each with a matching `ERROR_RESULT_*` static
whose message is non-NULL.

#### Scenario: Reference a file error code

- **WHEN** `ERROR_CODE_FILE_NOT_FOUND`, `ERROR_CODE_FILE_NOT_REGULAR`,
  `ERROR_CODE_FILE_EOF`, `ERROR_CODE_FILE_IO_FAILED` and
  `ERROR_CODE_FILE_NOT_OPEN` are referenced
- **THEN** they equal 16, 17, 18, 19 and 20 respectively

#### Scenario: Use a matching static

- **WHEN** `ERROR_RESULT_FILE_NOT_FOUND`, `ERROR_RESULT_FILE_NOT_REGULAR`,
  `ERROR_RESULT_FILE_EOF`, `ERROR_RESULT_FILE_IO_FAILED` and
  `ERROR_RESULT_FILE_NOT_OPEN` are used as error values
- **THEN** each `.code` equals the corresponding `ERROR_CODE_FILE_*` constant
- **AND** each `.message` is non-NULL

### Requirement: Error Result Preserves Code Width

`fun_error_result()` SHALL accept a 16-bit code, so every value representable in
`ErrorResult.code` (0-65535) reaches the struct unchanged. The caller is
responsible for passing a documented `ERROR_CODE_*` value; the constructor does
not reinterpret or validate it.

#### Scenario: Code above 255 survives construction

- **WHEN** `fun_error_result()` is called with a code of 305 or 600
- **THEN** the returned `ErrorResult.code` equals 305 or 600 respectively

#### Scenario: Code zero still means no error

- **WHEN** `fun_error_result()` is called with `ERROR_CODE_NO_ERROR`
- **THEN** `fun_error_is_ok()` reports true for the result

### Requirement: Platform Failures Are Translated

In file read, write, append, lock and change-notification operations, the
architecture layer SHALL translate an operating-system failure into a
documented `ERROR_CODE_*` value. It SHALL NOT store a raw `errno`,
`GetLastError()` value or `HRESULT`, and SHALL NOT use an unrelated code as a
generic placeholder. Stream read operations receive already-translated error
codes from the file module and SHALL propagate them unchanged.

#### Scenario: Translate a missing file

- **WHEN** the operating system reports `ENOENT`, `ERROR_FILE_NOT_FOUND` or
  `ERROR_PATH_NOT_FOUND` while opening a file
- **THEN** the error code is `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Translate a permission failure

- **WHEN** the operating system reports `EACCES`, `EPERM`, `EROFS`,
  `ERROR_ACCESS_DENIED` or `ERROR_WRITE_PROTECT` for a target that is not a
  directory
- **THEN** the error code is `ERROR_CODE_PERMISSION_DENIED`

#### Scenario: Translate a non-regular target

- **WHEN** the operating system reports `EISDIR`, `ENODEV`, `ERROR_DIRECTORY`,
  or a Windows open that is denied because the target has
  `FILE_ATTRIBUTE_DIRECTORY`
- **THEN** the error code is `ERROR_CODE_FILE_NOT_REGULAR`

#### Scenario: Translate an unmapped failure

- **WHEN** a platform failure has no more specific library code
- **THEN** the error code is `ERROR_CODE_FILE_IO_FAILED`
- **AND** `.message` still names the failing operation

#### Scenario: Translate a missing notification directory

- **WHEN** registering a change notification for a path whose parent directory
  does not exist
- **THEN** the error code is `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Never store a raw platform number

- **WHEN** any covered file, stream or change-notification operation fails
- **THEN** `ErrorResult.code` is one of the documented `ERROR_CODE_*` values
- **AND** no `errno`, `GetLastError()` value or `HRESULT` is stored verbatim

### Requirement: Path Open Error Mapping

Opening a path SHALL map the remaining platform failures as follows:
`ENOTDIR` to `ERROR_CODE_FILE_NOT_FOUND`; `ELOOP` to
`ERROR_CODE_PATH_INVALID`; `ENAMETOOLONG` and `ERROR_FILENAME_EXCED_RANGE` to
`ERROR_CODE_PATH_TOO_LONG`; `EOVERFLOW` to `ERROR_CODE_INTEGER_OVERFLOW`.

#### Scenario: Missing path component

- **WHEN** a path component exists but is not a directory (`ENOTDIR`)
- **THEN** the error code is `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Symlink loop

- **WHEN** the operating system reports `ELOOP`
- **THEN** the error code is `ERROR_CODE_PATH_INVALID`

#### Scenario: Over-long path

- **WHEN** the operating system reports `ENAMETOOLONG` or
  `ERROR_FILENAME_EXCED_RANGE`
- **THEN** the error code is `ERROR_CODE_PATH_TOO_LONG`

#### Scenario: Offset arithmetic overflow

- **WHEN** the operating system reports `EOVERFLOW`
- **THEN** the error code is `ERROR_CODE_INTEGER_OVERFLOW`

### Requirement: Operation Error Mapping

Failures of an operation on an already-open descriptor or handle SHALL map
`EBADF` and `ERROR_INVALID_HANDLE` to `ERROR_CODE_FILE_NOT_OPEN`, `EISDIR` and
`ENODEV` to `ERROR_CODE_FILE_NOT_REGULAR`, `EACCES`/`EPERM`/`EROFS` and
`ERROR_ACCESS_DENIED`/`ERROR_WRITE_PROTECT` to
`ERROR_CODE_PERMISSION_DENIED`, `ERROR_HANDLE_EOF` to
`ERROR_CODE_FILE_EOF`, and every other failure to
`ERROR_CODE_FILE_IO_FAILED`. Ring setup and submission failures SHALL never be
reported with a path code.

#### Scenario: Invalid descriptor

- **WHEN** a read, write or seek fails with `EBADF` or `ERROR_INVALID_HANDLE`
- **THEN** the error code is `ERROR_CODE_FILE_NOT_OPEN`

#### Scenario: Read at end of handle

- **WHEN** a read on an open handle reports `ERROR_HANDLE_EOF`
- **THEN** the error code is `ERROR_CODE_FILE_EOF`

#### Scenario: Ring setup failure

- **WHEN** `io_uring_setup` or `io_uring_enter` fails with `EINVAL`
- **THEN** the error code is `ERROR_CODE_FILE_IO_FAILED`
- **AND** not `ERROR_CODE_PATH_INVALID`

#### Scenario: IoRing HRESULT

- **WHEN** an IoRing call returns an `HRESULT` whose facility is
  `FACILITY_WIN32`
- **THEN** the embedded Win32 code is mapped through the platform table

#### Scenario: Non-Win32 HRESULT

- **WHEN** an `HRESULT` has a facility other than `FACILITY_WIN32`
- **THEN** the error code is `ERROR_CODE_FILE_IO_FAILED`

### Requirement: Stream Read Propagates File Error Codes

When a stream read operation fails, the stream module SHALL propagate the error code from the underlying file operation without substitution or remapping.

#### Scenario: File stream read fails with permission denied

- **WHEN** `fun_stream_read` is called on a file stream whose handle was opened for a file the caller cannot read
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_PERMISSION_DENIED`

#### Scenario: Stream from closed handle reports file not open

- **WHEN** `fun_stream_read` is called on a `FunStream` constructed from a `FileHandle` that was never successfully opened
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_OPEN`

### Requirement: Memory Error Codes

The error module SHALL define codes for memory failures:
`ERROR_CODE_MEMORY_ALLOCATION_FAILED` (260),
`ERROR_CODE_MEMORY_OPERATION_FAILED` (261) and
`ERROR_CODE_INVALID_ARGUMENT` (262), each with a matching `ERROR_RESULT_*`
static whose message is non-NULL.

#### Scenario: Reference a memory error code

- **WHEN** `ERROR_CODE_MEMORY_ALLOCATION_FAILED`,
  `ERROR_CODE_MEMORY_OPERATION_FAILED` and `ERROR_CODE_INVALID_ARGUMENT` are
  referenced
- **THEN** they equal 260, 261 and 262 respectively

#### Scenario: Use a matching static

- **WHEN** `ERROR_RESULT_MEMORY_ALLOCATION_FAILED`,
  `ERROR_RESULT_MEMORY_OPERATION_FAILED` and `ERROR_RESULT_INVALID_ARGUMENT`
  are used as error values
- **THEN** each `.code` equals the corresponding `ERROR_CODE_*` constant
- **AND** each `.message` is non-NULL

### Requirement: Memory Platform Error Mapping

Memory operations SHALL map platform failures as follows: `ENOMEM`,
`ERROR_NOT_ENOUGH_MEMORY` and `ERROR_OUTOFMEMORY` to
`ERROR_CODE_MEMORY_ALLOCATION_FAILED`; `EINVAL` and `ERROR_INVALID_PARAMETER`
to `ERROR_CODE_INVALID_ARGUMENT`; `EOVERFLOW` and `ERROR_ARITHMETIC_OVERFLOW`
to `ERROR_CODE_INTEGER_OVERFLOW`; every other failure to
`ERROR_CODE_MEMORY_OPERATION_FAILED`.

#### Scenario: Allocation failure

- **WHEN** the operating system reports `ENOMEM`,
  `ERROR_NOT_ENOUGH_MEMORY` or `ERROR_OUTOFMEMORY`
- **THEN** the error code is `ERROR_CODE_MEMORY_ALLOCATION_FAILED`

#### Scenario: Invalid argument

- **WHEN** the operating system reports `EINVAL` or `ERROR_INVALID_PARAMETER`
- **THEN** the error code is `ERROR_CODE_INVALID_ARGUMENT`

#### Scenario: Arithmetic overflow

- **WHEN** the operating system reports `EOVERFLOW` or
  `ERROR_ARITHMETIC_OVERFLOW`
- **THEN** the error code is `ERROR_CODE_INTEGER_OVERFLOW`

#### Scenario: Unmapped memory failure

- **WHEN** a platform memory failure has no more specific library code
- **THEN** the error code is `ERROR_CODE_MEMORY_OPERATION_FAILED`
- **AND** `.message` still names the failing operation

#### Scenario: Never store a raw platform number

- **WHEN** a covered memory operation fails
- **THEN** `ErrorResult.code` is one of the documented `ERROR_CODE_*` values
- **AND** no `errno` or `GetLastError()` value is stored verbatim

## Constraints
- Error code 0 ALWAYS indicates no error condition
- ErrorResult SHALL include both code and message for debugging
- Non-zero error codes indicate failure conditions
