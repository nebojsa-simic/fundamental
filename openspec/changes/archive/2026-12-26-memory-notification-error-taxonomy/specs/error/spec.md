# Spec Delta: Error

## ADDED Requirements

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

## MODIFIED Requirements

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
