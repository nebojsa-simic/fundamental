# Spec Delta: filesystem

## MODIFIED Requirements

### Requirement: Create empty file
The system SHALL create or truncate a zero-length regular file at a caller path, preserving any Path root and rejecting invalid root shapes, and SHALL return an error when the file cannot be created. It SHALL report an error, without rolling back the created or truncated file, when the platform reports a close failure. On Linux, a newly created file SHALL use mode 0644 subject to the process umask.

#### Scenario: Create a new empty file
- **WHEN** an empty file is created at a path whose parent directory exists
- **THEN** a zero-length file exists at that path

#### Scenario: Truncate an existing file
- **WHEN** an empty file is created at a path that already contains data
- **THEN** the file is truncated to zero length

#### Scenario: Parent directory missing
- **WHEN** an empty file is requested at a path whose parent directory does not exist
- **THEN** the operation returns an error

#### Scenario: Platform failure
- **WHEN** the platform cannot create the file (for example permission denied)
- **THEN** the operation returns an error describing the failure

#### Scenario: Create file at absolute, extended, device, and UNC-rooted targets
- **WHEN** `fun_filesystem_create_file` is called on Windows with a Path parsed from `<drive>:\<temp>\<unique_file>`, `\\?\<drive>:\<temp>\<unique_file>`, `\\.\<drive>:\<temp>\<unique_file>`, or `\\localhost\<drive>$\<temp>\<unique_file>`
- **THEN** the native path preserves the drive, extended/device prefix, or UNC root
- **AND** the zero-length file is created at the rooted temp target, not relative to the current directory

#### Scenario: Create file with unresolvable current root fails without file change
- **WHEN** `fun_filesystem_create_file` is called on Windows with a rootless absolute Path while the current drive or UNC root cannot be determined (forced via the test-only current-root failure seam hook)
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** no file is created or truncated

#### Scenario: Create file rejects invalid root shapes
- **WHEN** `fun_filesystem_create_file` is called with a Path whose `root` is non-NULL while `is_absolute = false`, empty, or ends with a separator
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** no file is created or truncated and the filesystem is unchanged

#### Scenario: Create file from a Windows rootless absolute Path
- **WHEN** `fun_filesystem_create_file` is called on Windows with a rootless absolute Path parsed from `\<unique_dir>\<unique_file>` (root NULL, `is_absolute = true`) while the current directory is on a drive or UNC share
- **THEN** the target resolves against the current root as `<drive>:\<unique_dir>\<unique_file>` or `\\localhost\<drive>$\<unique_dir>\<unique_file>`
- **AND** the file target is always inside the unique directory created at the root (never directly at the root; root-level directory create plus in-directory file create/delete probe must succeed or the I/O case skips)
- **AND** the zero-length file is created at that resolved target

#### Scenario: Create file rejects empty relative Path
- **WHEN** `fun_filesystem_create_file` is called with a relative rootless Path whose count is 0 and whose components array is non-NULL
- **THEN** it returns `ERROR_CODE_PATH_INVALID` before calling the platform file create
- **AND** no file is created or truncated

#### Scenario: Create file rejects NULL components Path
- **WHEN** `fun_filesystem_create_file` is called with a Path whose `components == NULL` (including count 0)
- **THEN** it returns `ERROR_CODE_NULL_POINTER` per validation precedence
- **AND** no file is created or truncated

#### Scenario: Create file on Linux applies creation mode
- **WHEN** `fun_filesystem_create_file` creates a new file on Linux while the process umask is `022`
- **THEN** the file exists as a zero-length regular file with mode `0644`

#### Scenario: Create file on Linux uses creation mode with permissive umask
- **WHEN** `fun_filesystem_create_file` creates a new file on Linux while the process umask is `000`
- **THEN** the file exists as a zero-length regular file with mode `0644`

#### Scenario: Create file on Linux honors restrictive umask
- **WHEN** `fun_filesystem_create_file` creates a new file on Linux while the process umask is `077`
- **THEN** the file exists as a zero-length regular file with mode `0600`

#### Scenario: Create file on Linux reports platform close failure
- **WHEN** `fun_filesystem_create_file` is called on Linux while the platform close failure is forced via the test-only file-create seam hook
- **THEN** it returns `ERROR_CODE_PERMISSION_DENIED`
- **AND** the zero-length file has been created at the target path
