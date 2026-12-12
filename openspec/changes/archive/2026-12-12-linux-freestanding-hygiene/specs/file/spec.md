# Spec Delta

## ADDED Requirements

### Requirement: Reads past the end of a file fail cleanly

When `offset` plus `bytes_to_read` exceeds the file size observed when the read starts, `fun_read_file_in_memory` SHALL complete with `ASYNC_ERROR` and a populated error code. The mmap strategy SHALL NOT map or copy beyond that observed size, because touching such a page raises a bus error (Linux) or an in-page exception (Windows) instead of returning an error.

#### Scenario: Buffer larger than the file

- **WHEN** `fun_read_file_in_memory` is called for a file with fewer bytes than `bytes_to_read`
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the process SHALL NOT crash

#### Scenario: Offset beyond the end of the file

- **WHEN** `offset` is greater than the file size
- **THEN** the result SHALL be `ASYNC_ERROR`

#### Scenario: Exact read still succeeds

- **WHEN** `offset == 0` and `bytes_to_read == file size`
- **THEN** the read SHALL succeed and copy exactly those bytes