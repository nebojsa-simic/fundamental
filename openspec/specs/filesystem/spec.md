## Purpose
Filesystem path operations built on the Path type: join, normalize, parent and filename extraction, and directory create/remove/list that convert Path to native strings at I/O boundaries.

## Requirements

### Requirement: Path Join Operation
The filesystem module SHALL provide function to join path components.

#### Scenario: Join two path components
- **WHEN** `fun_path_join(Path base, Path relative, Path output)` is called with valid Paths
- **THEN** output Path contains components from base followed by components from relative
- **AND** dot-dot (..) and dot (.) components are resolved during join
- **AND** output.is_absolute = base.is_absolute

### Requirement: Path Normalize Operation
The filesystem module SHALL provide function to normalize a Path by resolving relative components.

#### Scenario: Normalize path with relative components
- **WHEN** `fun_path_normalize(Path path, Path output)` is called
- **THEN** all `.` components are removed
- **AND** all `..` components resolve by removing preceding component
- **AND** `..` at root are safely discarded (cannot escape root)

### Requirement: Path Parent Extraction
The filesystem module SHALL provide function to extract parent directory from Path.

#### Scenario: Get parent of multi-component path
- **WHEN** `fun_path_get_parent(Path path, Path output)` is called
- **THEN** output contains all components except the last
- **AND** output.is_absolute = path.is_absolute

### Requirement: Path Filename Extraction
The filesystem module SHALL provide function to extract filename from Path.

#### Scenario: Get filename from path
- **WHEN** `fun_path_get_filename(Path path, Path output)` is called
- **THEN** output contains only the last component
- **AND** output.count = 1

### Requirement: Directory Create Operation
The filesystem module SHALL provide function to create directories using Path type.

#### Scenario: Create directory with Path
- **WHEN** `fun_filesystem_create_directory(Path path)` is called with valid Path
- **THEN** directory is created at specified location
- **AND** parent directories are created if they don't exist
- **AND** Path is converted to native string for system call

### Requirement: Directory Remove Operation
The filesystem module SHALL provide function to remove directories using Path type.

#### Scenario: Remove empty directory
- **WHEN** `fun_filesystem_remove_directory(Path path)` is called with Path to empty directory
- **THEN** directory is removed
- **AND** error is returned if directory is not empty

### Requirement: Directory List Operation
The filesystem module SHALL provide function to list directory contents using Path type, with each entry prefixed by its type.

#### Scenario: List directory contents
- **WHEN** `fun_filesystem_list_directory(Path path, Memory output)` is called
- **THEN** directory entries are written to output buffer in TSV format: `D\tname\n` for directories and `F\tname\n` for regular files
- **AND** entries are separated by newlines
- **AND** Path is converted to native string for system call

#### Scenario: Entry type detection at listing time
- **WHEN** `fun_filesystem_list_directory` is called
- **THEN** each entry's type is determined using information available from the OS directory iteration (no additional stat calls per entry)

### Requirement: Create empty file
The system SHALL create or truncate a zero-length regular file at a caller
path, and SHALL return an error when the file cannot be created.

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
- **WHEN** the platform cannot create the file (for example, permission denied)
- **THEN** the operation returns an error describing the failure
