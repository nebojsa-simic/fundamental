# Spec Delta: Error

## MODIFIED Requirements

### Requirement: Platform Failures Are Translated

In file read, write, append and lock operations, the architecture layer SHALL translate an operating-system failure into a documented `ERROR_CODE_*` value. It SHALL NOT store a raw `errno`, `GetLastError()` value or `HRESULT`, and SHALL NOT use an unrelated code as a generic placeholder. Stream read operations receive already-translated error codes from the file module and SHALL propagate them unchanged.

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

#### Scenario: Never store a raw platform number

- **WHEN** any covered file or stream operation fails
- **THEN** `ErrorResult.code` is one of the documented `ERROR_CODE_*` values
- **AND** no `errno`, `GetLastError()` value or `HRESULT` is stored verbatim

## ADDED Requirements

### Requirement: Stream Read Propagates File Error Codes

When a stream read operation fails, the stream module SHALL propagate the error code from the underlying file operation without substitution or remapping.

#### Scenario: File stream read fails with permission denied

- **WHEN** `fun_stream_read` is called on a file stream whose handle was opened for a file the caller cannot read
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_PERMISSION_DENIED`

#### Scenario: Stream from closed handle reports file not open

- **WHEN** `fun_stream_read` is called on a `FunStream` constructed from a `FileHandle` that was never successfully opened
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_OPEN`