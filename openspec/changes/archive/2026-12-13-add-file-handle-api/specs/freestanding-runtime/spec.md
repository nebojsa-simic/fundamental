# Spec Delta: Freestanding Runtime

## ADDED Requirements

### Requirement: Freestanding filesystem size probe links without libc

`fun_platform_file_size` SHALL obtain a file's size with a direct `stat` syscall
on Linux-amd64, so the filesystem units link into a `-nostdlib -ffreestanding`
demo with no undefined libc symbol. The reported size and the directory refusal
SHALL be unchanged.

#### Scenario: Freestanding demo links the filesystem units

- **WHEN** a Linux-amd64 demo that compiles `arch/filesystem/linux-amd64/file_size.c`
  is linked with `-nostdlib -ffreestanding`
- **THEN** the link SHALL succeed
- **AND** there SHALL be no undefined reference to `stat`

#### Scenario: Size of a regular file

- **WHEN** `fun_file_size` is called for an existing regular file
- **THEN** it SHALL report the file's byte length

#### Scenario: Directory is refused

- **WHEN** `fun_file_size` is called for a directory
- **THEN** it SHALL fail with `ERROR_CODE_PATH_INVALID`
