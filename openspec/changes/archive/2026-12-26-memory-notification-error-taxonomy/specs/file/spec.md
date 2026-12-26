# Spec Delta: File

## MODIFIED Requirements

### Requirement: File Change Notification System

The file module SHALL provide file change monitoring using platform APIs.
Platform setup failures during registration SHALL report documented file error
codes: a missing parent directory reports `ERROR_CODE_FILE_NOT_FOUND`,
unclassified setup failures default to `ERROR_CODE_FILE_IO_FAILED`, and a path
of 512 bytes or more reports `ERROR_CODE_PATH_TOO_LONG` without overflowing the
path buffer or touching the OS. Memory-allocation and null-argument failures
are outside this requirement.

#### Scenario: Register for file change notifications

- **WHEN** fun_register_file_change_notification(path, callback) is called
- **THEN** system subscribes to platform file monitoring (inotify, FSEvents, etc.)
- **AND** callback function is invoked when changes are detected on the file
- **AND** AsyncResult indicates completion or error status

#### Scenario: Unregister file notification

- **WHEN** fun_unregister_file_change_notification(path) is called
- **THEN** file change monitoring is cancelled for specified path
- **AND** no further callbacks are delivered for that file

#### Scenario: Missing parent directory

- **WHEN** `fun_register_file_change_notification` is called for a path whose
  parent directory does not exist
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Over-long notification path

- **WHEN** `fun_register_file_change_notification` is called with a UTF-8 path
  of 512 bytes or more
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_PATH_TOO_LONG`
- **AND** no buffer overflow occurs and no platform monitoring setup is started

#### Scenario: Unclassified setup failure

- **WHEN** platform setup during registration fails for a reason with no more
  specific file code
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_IO_FAILED`
- **AND** `.message` names the failing operation
