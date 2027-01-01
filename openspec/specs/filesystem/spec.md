## Purpose
Filesystem path operations built on the Path type: join, normalize, parent and filename extraction, and directory create/remove/list that convert Path to native strings at I/O boundaries.

## Requirements

### Requirement: Path Join Operation
The filesystem module SHALL provide function to join path components and preserve the base Path root and absoluteness.

#### Scenario: Join two path components
- **WHEN** `fun_path_join(Path base, Path relative, Path output)` is called with valid Paths
- **THEN** output Path contains components from base followed by components from relative
- **AND** dot-dot (..) and dot (.) components are resolved during join
- **AND** output.is_absolute = base.is_absolute

#### Scenario: Join preserves base root
- **WHEN** `fun_path_join` is called with an absolute base Path whose `root` is `C:` or `\\server\share`
- **THEN** the output Path `root` equals the base root and `is_absolute` equals base.is_absolute
- **AND** the output root points to the same storage as the base root

#### Scenario: Join dot-dot onto root-only absolute base is discarded
- **WHEN** base is root-only absolute (`C:`, `\\server\share`, POSIX `/`, or Windows rootless absolute `\`/`/` with root NULL/is_absolute true/count 0) and relative is `..`
- **THEN** `..` cannot escape root and is discarded, preserving base root/absoluteness with count 0 (Windows rootless absolute renders resolved current root plus separator)

#### Scenario: Join empty absolute base preserves base root
- **WHEN** base has count 0, `is_absolute = true`, root `C:`, and relative has components ["foo"]
- **THEN** output has root `C:`, is_absolute = true, components ["foo"], rendering `C:` plus platform separator plus `foo` (`C:\foo` on Windows, `C:/foo` where `/` is the separator)

#### Scenario: Join rejects invalid root shapes
- **WHEN** base or relative is an input Path violating structural root invariants
- **THEN** `fun_path_join` returns `ERROR_CODE_PATH_INVALID` and leaves output unchanged

### Requirement: Path Normalize Operation
The filesystem module SHALL provide function to normalize a Path by resolving relative components while preserving its root.

#### Scenario: Normalize path with relative components
- **WHEN** `fun_path_normalize(Path path, Path output)` is called
- **THEN** all `.` components are removed
- **AND** all `..` components resolve by removing preceding component
- **AND** `..` at root are safely discarded (cannot escape root)

#### Scenario: Normalize preserves root
- **WHEN** `fun_path_normalize` is called with a Path whose `root` is `\\server\share`
- **THEN** the output Path `root` equals `\\server\share` and `is_absolute` equals the input value

#### Scenario: Normalize empty path preserves root and absoluteness
- **WHEN** `fun_path_normalize` is called with count 0 Path root `C:` (or relative rootless)
- **THEN** output succeeds with count 0 and preserves input root/is_absolute

#### Scenario: Normalize rejects invalid root shapes
- **WHEN** input violates structural root invariants
- **THEN** `fun_path_normalize` returns `ERROR_CODE_PATH_INVALID` and leaves output unchanged

### Requirement: Path Parent Extraction
The filesystem module SHALL provide function to extract parent directory from Path while preserving its root and absoluteness.

#### Scenario: Get parent of multi-component path
- **WHEN** `fun_path_get_parent(Path path, Path output)` is called
- **THEN** output contains all components except the last
- **AND** output.is_absolute = path.is_absolute

#### Scenario: Parent extraction preserves root
- **WHEN** `fun_path_get_parent` is called with a Path whose `root` is `C:` or `\\?\C:`
- **THEN** the output Path `root` equals the input root and `is_absolute` equals path.is_absolute

#### Scenario: Parent of rooted child and count-0 Path preserve root
- **WHEN** `fun_path_get_parent` receives root `C:` + ["foo"], or a count-0 Path with root `C:` or relative rootless
- **THEN** output succeeds with count 0 and preserves input root/is_absolute (root-only `C:` remains root `C:`)

#### Scenario: Parent extraction rejects invalid root shapes
- **WHEN** input violates structural root invariants
- **THEN** `fun_path_get_parent` returns `ERROR_CODE_PATH_INVALID` and leaves output unchanged

### Requirement: Path Filename Extraction
The filesystem module SHALL provide function to extract filename from Path while preserving its root and absoluteness.

#### Scenario: Get filename from path
- **WHEN** `fun_path_get_filename(Path path, Path output)` is called
- **THEN** output contains only the last component
- **AND** output.count = 1

#### Scenario: Filename extraction preserves root
- **WHEN** `fun_path_get_filename` is called with an absolute Path whose `root` is `C:`
- **THEN** the output Path `root` equals `C:` and `is_absolute` equals path.is_absolute

#### Scenario: Filename of count-0 Path preserves root
- **WHEN** `fun_path_get_filename` receives a count-0 Path with root `C:` or relative rootless
- **THEN** output succeeds with count 0 and preserves input root/is_absolute

#### Scenario: Filename extraction rejects invalid root shapes
- **WHEN** input violates structural root invariants
- **THEN** `fun_path_get_filename` returns `ERROR_CODE_PATH_INVALID` and leaves output unchanged

### Requirement: Directory Create Operation
The filesystem module SHALL provide function to create directories using Path type, preserving any explicit root and creating parent directories only beneath that root.

#### Scenario: Create directory with Path
- **WHEN** `fun_filesystem_create_directory(Path path)` is called with valid Path
- **THEN** directory is created at specified location
- **AND** parent directories are created if they don't exist
- **AND** Path is converted to native string for system call

#### Scenario: Create nested directories and parents under a Windows UNC root
- **WHEN** `fun_filesystem_create_directory` is called on Windows with a Path parsed from `\\localhost\<drive>$\...\parent\leaf`
- **THEN** directories are created at the UNC path's `parent` and `leaf` beneath the share root
- **AND** the share root still exists unchanged
- **AND** no relative `localhost\<drive>$\...` directory tree is created in the current directory

#### Scenario: Create directory from a forward-slash Windows UNC path
- **WHEN** `fun_filesystem_create_directory` is called on Windows with a Path parsed from `//localhost/<drive>$/.../dir`
- **THEN** the directory is created at the canonical `\\localhost\<drive>$\...\dir` UNC target
- **AND** no relative `localhost\<drive>$\...` tree is created in the current directory

#### Scenario: Parent creation stops at the explicit root
- **WHEN** `fun_filesystem_create_directory` is called with a Path carrying an explicit drive, extended/device, or UNC root
- **THEN** parent directories are created only for components beneath that root and the target directory exists at the rooted path
- **AND** the drive root, extended/device prefix, or UNC share root still exists unchanged
- **AND** no directory named after the root prefix (such as a relative `server` or `share` directory) appears in the current directory

#### Scenario: Parent creation starts after root_prefix_len at first component
- **WHEN** `fun_filesystem_create_directory` creates `<drive>:\<unique_dir>\<leaf>` or `\\localhost\<drive>$\<unique_dir>\<leaf>`
- **THEN** parent creation starts at `root_prefix_len` (rendered root bytes including its following separator: `<drive>:\` length 3, `\\localhost\<drive>$\` length 15), the first component character
- **AND** `<unique_dir>` and `<leaf>` exist beneath the root
- **AND** the drive/share root still exists unchanged and no relative `C:`/`localhost\...`/`server`/`share` tree appears in the current directory

#### Scenario: Root-only target does not create its root
- **WHEN** `fun_filesystem_create_directory` is called with a root-only absolute Path whose canonical root is `C:`, `\\?\C:`, `\\.\C:`, or `\\server\share` (rendered as root plus separator), or whose root is NULL with `is_absolute = true` (Windows rootless `\`/`/` or POSIX `/`)
- **THEN** the existing root remains in place and no new directories are created anywhere
- **AND** the call returns success idempotently

#### Scenario: Create directory under an extended drive prefix
- **WHEN** `fun_filesystem_create_directory` is called on Windows with a Path parsed from `\\?\<drive>:\<temp>\<unique_dir>\leaf`
- **THEN** the platform path keeps the `\\?\<drive>:` prefix and drive
- **AND** `<unique_dir>` and `leaf` exist beneath the temp target
- **AND** no relative directory named `<unique_dir>` is created in the current directory

#### Scenario: Create and remove directory under a device drive prefix
- **WHEN** `fun_filesystem_create_directory` is called on Windows with a Path parsed from `\\.\<drive>:\<temp>\<unique_dir>\leaf`, then `fun_filesystem_remove_directory` is called on the leaf and `<unique_dir>`
- **THEN** the platform path keeps the `\\.\<drive>:` prefix and drive
- **AND** `<unique_dir>` and `leaf` are created beneath the temp target and both empty directories are removed

#### Scenario: Create directory from a rooted Windows path under UNC cwd
- **WHEN** `fun_filesystem_create_directory` is called on Windows with a Path parsed from `\<unique_dir>\<leaf>` while the current directory is a UNC directory on `\\localhost\<drive>$`
- **THEN** the target resolves to `\\localhost\<drive>$\<unique_dir>\<leaf>`
- **AND** `<unique_dir>` is created beneath the share root across `root_prefix_len` and `<leaf>` beneath `<unique_dir>`

### Requirement: Directory Remove Operation
The filesystem module SHALL provide function to remove directories using Path type while preserving any explicit or resolved root.

#### Scenario: Remove empty directory
- **WHEN** `fun_filesystem_remove_directory(Path path)` is called with Path to empty directory
- **THEN** directory is removed
- **AND** error is returned if directory is not empty

#### Scenario: Remove empty directory under a Windows UNC root
- **WHEN** `fun_filesystem_remove_directory` is called on Windows with a Path parsed from `\\localhost\<drive>$\...\temp\empty_dir` for an existing empty directory
- **THEN** the native path keeps the `\\localhost\<drive>$\...` root
- **AND** the empty directory is removed and the share root remains unchanged

#### Scenario: Remove non-empty directory under a Windows UNC root
- **WHEN** `fun_filesystem_remove_directory` is called on Windows with a Path parsed from `\\localhost\<drive>$\...\temp\nonempty_dir` for an existing directory containing a file
- **THEN** it returns `ERROR_CODE_DIRECTORY_NOT_EMPTY`
- **AND** the directory and contained file remain present

#### Scenario: Remove empty directory under extended and device drive roots
- **WHEN** `fun_filesystem_remove_directory` is called on Windows with a Path parsed from `\\?\<drive>:\<temp>\ext_dir` or `\\.\<drive>:\<temp>\dev_dir`
- **THEN** the directory is removed at the prefixed drive path
- **AND** no relative directory with the same leaf name is removed from the current directory

### Requirement: Directory List Operation
The filesystem module SHALL provide function to list directory contents using Path type, with each entry prefixed by its type, preserving any explicit or resolved root.

#### Scenario: List directory contents
- **WHEN** `fun_filesystem_list_directory(Path path, Memory output)` is called
- **THEN** directory entries are written to output buffer in TSV format: `D\tname\n` for directories and `F\tname\n` for regular files
- **AND** entries are separated by newlines
- **AND** Path is converted to native string for system call

#### Scenario: Entry type detection at listing time
- **WHEN** `fun_filesystem_list_directory` is called
- **THEN** each entry's type is determined using information available from the OS directory iteration (no additional stat calls per entry)

#### Scenario: List directory under a Windows UNC root
- **WHEN** `fun_filesystem_list_directory` is called on Windows with a Path parsed from `//localhost/<drive>$/.../dir`
- **THEN** the native path is canonicalized to `\\localhost\<drive>$\...\dir`
- **AND** the directory contents are listed in TSV format

#### Scenario: List directory under extended and device drive roots
- **WHEN** `fun_filesystem_list_directory` is called on Windows with a Path parsed from `\\?\<drive>:\<temp>\dir` or `\\.\<drive>:\<temp>\dir`
- **THEN** the native path preserves the respective `\\?\<drive>:` or `\\.\<drive>:` root and the entries are listed in TSV format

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

### Requirement: Windows Rooted Path Resolution for Directory Operations
On Windows, create, remove and list operations SHALL resolve an absolute Path with no explicit root (such as `\foo` or `/foo`) at the I/O boundary against the current drive, or the current UNC share when the current directory is UNC. If the current root cannot be determined the operation SHALL return `ERROR_CODE_PATH_INVALID` and perform no filesystem change.

#### Scenario: Rooted path create resolves under drive cwd
- **WHEN** `fun_filesystem_create_directory` is called on Windows with a Path parsed from `\<unique_dir>\<leaf>` and the current directory is on drive `<drive>:`
- **THEN** the operation creates `<drive>:\<unique_dir>\<leaf>` (resolved against the drive root across `root_prefix_len`) with `<unique_dir>` beneath the drive root and `<leaf>` beneath `<unique_dir>`

#### Scenario: Rooted path remove resolves under drive cwd
- **WHEN** `fun_filesystem_remove_directory` is called on Windows with a rooted Path parsed from `\<unique_dir>\<leaf>` or `\<unique_dir>` while the current directory is on drive `<drive>:`
- **THEN** the operation removes the corresponding empty directory at `<drive>:\<unique_dir>\<leaf>` or `<drive>:\<unique_dir>`
- **AND** no relative directory tree is removed from the current directory

#### Scenario: Rooted path list resolves under drive cwd
- **WHEN** `fun_filesystem_list_directory` is called on Windows with a rooted Path parsed from `\<unique_dir>` while the current directory is on drive `<drive>:`
- **THEN** the operation lists `<drive>:\<unique_dir>` in TSV format (containing `<leaf>` as expected)

#### Scenario: Rooted path create resolves under UNC cwd
- **WHEN** `fun_filesystem_create_directory` is called on Windows with a Path parsed from `\<unique_dir>\<leaf>` and the current directory is a UNC directory `\\localhost\<drive>$\...\temp`
- **THEN** the operation creates `\\localhost\<drive>$\<unique_dir>\<leaf>` (the share root, dropping the cwd subdirectories) with `<unique_dir>` beneath the share root across `root_prefix_len` and `<leaf>` beneath `<unique_dir>`
- **AND** the UNC share root is preserved and the share's parent directories are unchanged

#### Scenario: Rooted path remove resolves under UNC cwd
- **WHEN** `fun_filesystem_remove_directory` is called on Windows with a rooted Path parsed from `\<unique_dir>\<leaf>` or `\<unique_dir>` while the current directory is a UNC directory `\\localhost\<drive>$\...\temp`
- **THEN** the operation removes the corresponding empty directory at `\\localhost\<drive>$\<unique_dir>\<leaf>` or `\\localhost\<drive>$\<unique_dir>`
- **AND** no relative directory tree is removed from the current directory

#### Scenario: Rooted path list resolves under UNC cwd
- **WHEN** `fun_filesystem_list_directory` is called on Windows with a rooted Path parsed from `\<unique_dir>` while the current directory is a UNC directory `\\localhost\<drive>$\...\temp`
- **THEN** the operation lists `\\localhost\<drive>$\<unique_dir>` in TSV format (containing `<leaf>` as expected)

#### Scenario: Rooted path with no resolvable current root fails without filesystem change
- **WHEN** create, remove or list is called on Windows with a rootless absolute Path while the current drive or UNC root cannot be determined (forced via the test-only current-root failure seam hook)
- **THEN** the operation returns `ERROR_CODE_PATH_INVALID`
- **AND** no directory is created, removed or listed and no relative path tree appears in the current directory

### Requirement: Directory Operations Reject Invalid Root Shapes
Directory create, remove and list SHALL reject a Path violating the structural root invariants (non-NULL root with `is_absolute = false`, empty root string, or root ending in `/` or `\`) with `ERROR_CODE_PATH_INVALID` without modifying the filesystem.

#### Scenario: Invalid root shape rejected by create/remove/list
- **WHEN** create, remove or list is called with a Path whose `root` is non-NULL while `is_absolute = false`, empty, or ends with a separator
- **THEN** the operation returns `ERROR_CODE_PATH_INVALID`
- **AND** no directory is created, removed or listed and the filesystem is unchanged

### Requirement: Directory Operations Reject Relative Empty Path
Directory create, remove and list SHALL reject a relative rootless Path with zero components (count = 0, `is_absolute = false`, root NULL, non-NULL components array) with `ERROR_CODE_PATH_INVALID` before calling the platform; a count = 0 Path with `components == NULL` SHALL return `ERROR_CODE_NULL_POINTER`.

#### Scenario: Relative empty Path rejected by create/remove/list
- **WHEN** create, remove or list is called with a relative rootless Path whose count is 0 and components array is non-NULL
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** no directory is created, removed or listed anywhere, including the current directory

#### Scenario: NULL components Path rejected by create/remove/list
- **WHEN** create, remove or list is called with a Path whose `components == NULL` (including count 0)
- **THEN** it returns `ERROR_CODE_NULL_POINTER` before calling the platform
- **AND** no directory is created, removed or listed anywhere, including the current directory

### Requirement: POSIX Double-Slash Absolute Paths
On POSIX platforms, paths beginning with `//` SHALL remain ordinary absolute paths with no explicit root and collapsed leading separators; they SHALL NOT be treated as UNC paths. Directory create, remove and list SHALL operate on the resulting single-slash absolute path.

#### Scenario: Create directory from a POSIX double-slash path
- **WHEN** `fun_filesystem_create_directory` is called on POSIX with a Path parsed from a unique `//`-prefixed path under the platform temp root (for temp root `/tmp`: `//tmp/fun_fs_<pid>_<counter>/leaf`, built as `//` + temp-root-without-leading-slash + `/fun_fs_<pid>_<counter>/leaf`)
- **THEN** the directory exists at `/tmp/fun_fs_<pid>_<counter>/leaf`
- **AND** the call returns success

#### Scenario: List and remove directory from a POSIX double-slash path
- **WHEN** `fun_filesystem_list_directory` or `fun_filesystem_remove_directory` is called on POSIX with a Path parsed from that unique `//`-prefixed fixture path
- **THEN** the operation targets the same single-slash absolute fixture directory
- **AND** listing returns the directory contents and removal removes the empty directory
