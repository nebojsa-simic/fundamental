# Spec Delta: filesystem-walk

## MODIFIED Requirements

### Requirement: Walk Initialisation
The filesystem module SHALL initialise a streaming directory walk using caller-provided work memory, opening the root directory handle immediately with root-aware rendering and defined root-shape errors. On error it SHALL return an error, open no directory handle, keep `fun_filesystem_walk_close` safe, and leave work_mem bytes unspecified (may be zeroed).

#### Scenario: Successful initialisation
- **WHEN** `fun_filesystem_walk_init(FunWalkState *state, Memory work_mem, Path root)` is called with valid arguments and work_mem of at least `fun_filesystem_walk_memory_size()` bytes
- **THEN** the walker is ready to yield entries
- **AND** the root directory handle is open

#### Scenario: Root directory does not exist
- **WHEN** `fun_filesystem_walk_init` is called with a root path that does not exist
- **THEN** an error result is returned

#### Scenario: Null arguments
- **WHEN** `fun_filesystem_walk_init` is called with a null state or null work_mem
- **THEN** an error result is returned

#### Scenario: Root-only absolute root initialisation
- **WHEN** `fun_filesystem_walk_init` is called with a valid absolute Path that has zero components and a non-NULL components array: explicit root `C:` or `\\server\share`, extended/device root `\\?\C:` or `\\.\C:`, extended UNC root `\\?\UNC\server\share` (all canonical without trailing separator), a POSIX `/` with root NULL, or a Windows rootless `\`/`/` with root NULL
- **THEN** the root renders as root plus separator (`C:\`, `\\server\share\`, `\\?\C:\`, `\\.\C:\`, `\\?\UNC\server\share\`) with a Windows rootless root resolved against the current drive or UNC share
- **AND** the walker opens that root directory when the platform accepts it (extended UNC I/O availability probed) and is ready to yield its contents

#### Scenario: Relative empty Path root rejected
- **WHEN** `fun_filesystem_walk_init` is called with a Path that has zero components, `is_absolute = false`, root NULL, and a non-NULL components array
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it opens no directory handle

#### Scenario: Null components root rejected
- **WHEN** `fun_filesystem_walk_init` is called with a Path whose `components` is NULL, including when count is zero
- **THEN** it returns `ERROR_CODE_NULL_POINTER`
- **AND** it opens no directory handle

#### Scenario: Rootless absolute walk root with unresolvable current root rejected
- **WHEN** `fun_filesystem_walk_init` is called on Windows with a rootless absolute root such as `\` or `\dir` while the current drive or UNC root cannot be determined
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it opens no directory handle and `fun_filesystem_walk_close` is safe/no-op on the failed state
- **AND** work_mem bytes are unspecified (caller-owned storage may have been zeroed before the error)

#### Scenario: Invalid root invariants rejected
- **WHEN** `fun_filesystem_walk_init` is called with a Path whose `root` is non-NULL while `is_absolute = false`, empty, or ends with a separator
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it opens no directory handle

## ADDED Requirements

### Requirement: Walk Entry Path Root Preservation
Each yielded `FileEntry` path SHALL carry the root of the walked directory in `entry.path.root` so `fun_path_to_string` reproduces the full drive, UNC, extended/device, or resolved current root prefix. Child paths SHALL join the base and entry name with a single separator even when the base is root-only. Walk work memory SHALL remain fixed caller-provided memory with no heap allocation.

#### Scenario: UNC walk entry paths retain root
- **WHEN** a walk is rooted at a Path parsed from `\\server\share\dir` on Windows
- **THEN** each yielded `entry.path` has `is_absolute = true` and `root = \\server\share`
- **AND** `fun_path_to_string(entry.path, ...)` produces `\\server\share\dir\...` for every entry

#### Scenario: Drive, extended/device, and extended UNC walk entry paths retain root
- **WHEN** a walk is rooted at a Path parsed from `C:\dir`, `\\?\C:\dir`, `\\.\C:\dir`, or `\\?\UNC\server\share\dir` on Windows
- **THEN** each yielded `entry.path.root` equals `C:`, `\\?\C:`, `\\.\C:`, or `\\?\UNC\server\share` respectively
- **AND** rendered entry paths start with the same drive/prefix and a single separator (for extended UNC, `\\?\UNC\server\share\dir\...`)

#### Scenario: Rooted root resolves and carries current root in entries
- **WHEN** a walk root is a rootless absolute Path parsed from `\dir` or `/dir` on Windows while the current directory is on a drive or is UNC
- **THEN** yielded entry paths carry the resolved root (`C:` or `\\server\share`)
- **AND** rendered entry paths use that resolved root followed by a single separator and components

#### Scenario: Root-only base builds child paths with one separator
- **WHEN** a walk is rooted at a root-only absolute Path such as canonical root `C:`, `\\server\share`, `\\?\C:`, `\\.\C:`, or `\\?\UNC\server\share` (rendered root plus separator), POSIX `/`, or a Windows rootless `\`/`/`
- **THEN** child entry paths contain exactly one separator between the root and the entry name
- **AND** each child path carries the root (explicit root, or the resolved current root for a Windows rootless root)

#### Scenario: Entry path root shares work-memory lifetime
- **WHEN** a `FileEntry` is returned by `fun_filesystem_walk_next`
- **THEN** `entry.path.root` is valid only until the next call to `fun_filesystem_walk_next`, consistent with `entry.path.components` and `entry->name`
- **AND** no heap allocation is performed and `fun_filesystem_walk_memory_size()` is unchanged

### Requirement: Walk Entry Error Propagation
Walk entry construction errors SHALL be reported explicitly instead of silently dropping entries. If the child raw path exceeds FUN_WALK_PATH_SIZE, `fun_filesystem_walk_next` returns value=false with `ERROR_CODE_PATH_TOO_LONG`; if parsing the child path exceeds FUN_WALK_MAX_COMPONENTS, it returns value=false with the parse error code. In both cases all open handles are closed, no entry is skipped, subsequent calls return value=false without error, and walk close is safe.

#### Scenario: Child raw path exceeds FUN_WALK_PATH_SIZE
- **WHEN** `fun_filesystem_walk_next` builds a child raw path that would exceed `FUN_WALK_PATH_SIZE`
- **THEN** it returns value=false with `result.error = ERROR_CODE_PATH_TOO_LONG`
- **AND** all open directory handles are closed (same as walk close, and a later `fun_filesystem_walk_close` is safe)
- **AND** no child entry is silently skipped and a subsequent call returns value=false with `ERROR_CODE_NO_ERROR`

#### Scenario: Child path exceeds FUN_WALK_MAX_COMPONENTS
- **WHEN** a walk root Path has 32 components (`FUN_WALK_MAX_COMPONENTS`) and contains a child entry that would need 33 components
- **THEN** child conversion fails and `fun_filesystem_walk_next` returns value=false with the parse conversion error code (`ERROR_CODE_BUFFER_TOO_SMALL`)
- **AND** all open directory handles are closed (a later `fun_filesystem_walk_close` is safe)
- **AND** the over-capacity child is not silently skipped or yielded and a subsequent call returns value=false with `ERROR_CODE_NO_ERROR`
