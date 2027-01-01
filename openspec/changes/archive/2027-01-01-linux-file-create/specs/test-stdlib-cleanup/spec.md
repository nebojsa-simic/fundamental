# Spec Delta: test-stdlib-cleanup

## MODIFIED Requirements

### Requirement: Seam and shared file operations prefer library primitives

Tests SHALL use matching library primitives:
`fun_filesystem_create_directory`/`remove_directory`/`list_directory`,
`fun_file_size`, `fun_file_exists`, `fun_filesystem_create_file`,
`fun_file_open`/`fun_write_memory_to_file`/`fun_read_file_in_memory`,
`fun_filesystem_walk_init`/`next`/`close`. `fun_filesystem_create_file`
is cross-platform (zero-length create/truncate); native non-truncating
create/delete and non-empty fixture seams are seam-only, like symlink/FIFO,
ACL/ownership, metadata.

#### Scenario: Library operations use library primitives

- **WHEN** a test creates/removes/lists a directory, checks existence or size, reads/writes a whole file, or walks a tree using an implemented semantic-matching primitive
- **THEN** it calls the corresponding `fun_filesystem_*`, `fun_file_*`, `fun_write_memory_to_file` or `fun_filesystem_walk_*` primitive rather than `CreateDirectoryA`/`RemoveDirectoryA`/`stat`/`opendir`/`readdir`/`FindFirstFileA`/`GetFileAttributesA`

#### Scenario: Native-only operations remain in seam units

- **WHEN** a test must create a fixture without truncating an existing file (`open`/`CreateFile` non-truncating), delete a file (`unlink`/`DeleteFileA`), create a symlink or FIFO, set ACL/ownership/permissions, or inspect metadata not exposed by the library
- **THEN** that operation is implemented in a platform seam unit using native OS APIs

#### Scenario: File creation uses library primitive

- **WHEN** a test creates or truncates a file to zero length using an implemented semantic-matching primitive
- **THEN** it calls `fun_filesystem_create_file` instead of a native `open`/`CreateFile` truncating create
- **AND** native content-writing fixture seams remain permitted for non-empty fixture data
