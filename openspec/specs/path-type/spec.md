## Purpose
The Path type: representing filesystem paths as component arrays without separators, with string conversion, join, normalize, parent and filename extraction, component access, and validation.

## Requirements

### Requirement: Path Separator Access
The filesystem module SHALL retain the `fun_path_separator()` function to provide platform-specific path separator character for manual string construction scenarios.

#### Scenario: Get separator on Windows
- **WHEN** `fun_path_separator()` is called on Windows platform
- **THEN** the function returns backslash character `'\\'`

#### Scenario: Get separator on POSIX
- **WHEN** `fun_path_separator()` is called on POSIX/Linux platform
- **THEN** the function returns forward slash character `'/'`

#### Scenario: Manual path construction use case
- **WHEN** user needs to manually construct or parse path strings outside the Path API
- **THEN** `fun_path_separator()` provides the correct character for the current platform

### Requirement: Path Type Definition
The filesystem module SHALL define a Path type that represents file system paths as arrays of string components without platform-specific separators, plus a canonical root string when the path has an explicit root.

#### Scenario: Path struct definition
- **WHEN** the Path type is defined
- **THEN** it contains a `components` field as array of `const char *` pointers
- **AND** it contains a `count` field indicating number of components currently in use
- **AND** it contains an `is_absolute` boolean field indicating absolute vs relative path
- **AND** it contains a `capacity` field, after `is_absolute`, indicating how many pointer slots the components array can hold

#### Scenario: OutputPath typedef definition
- **WHEN** the OutputPath type is defined
- **THEN** it is a typedef for `Path *` to follow library output parameter conventions
- **AND** it is used for all functions that output Path values

#### Scenario: Path component representation
- **WHEN** a Path represents a directory structure
- **THEN** each component is a single directory or filename without platform separators (`/` and `\` on Windows; only `/` on POSIX, where `\` is a valid component character)
- **AND** `.` and `..` may be preserved as components by parsing and are removed only by normalization

#### Scenario: Path root field definition
- **WHEN** the Path type is defined
- **THEN** it contains a `root` field after `capacity`
- **AND** `root` is a `const char *` holding a canonical root prefix without a trailing separator, or NULL when the path has no explicit root
- **AND** a canonical root produced by parsing is one of a Windows drive (`C:`), an extended/device drive (`\\?\C:` or `\\.\C:`), a UNC share (`\\server\share`), an extended UNC share (`\\?\UNC\server\share`), or NULL
- **AND** `root` is NULL for relative paths and for Windows rooted paths whose root is resolved from the current drive or UNC directory at render or I/O time
- **AND** hand-built Paths are validated only for the structural root invariants in "Hand-built Path Root Invariants"; non-canonical root text satisfying those invariants is rendered verbatim without normalization

#### Scenario: Root field defaults to NULL
- **WHEN** a Path is initialized with the four-field aggregate form (`components`, `count`, `is_absolute`, `capacity`)
- **THEN** its `root` field is NULL

#### Scenario: Root pointer lifetime
- **WHEN** a Path has a non-NULL `root`
- **THEN** `root` points into storage owned by the caller, the mutable input buffer of parsing, or the input Path inherited by a derived Path
- **AND** the Path does not allocate or own the root storage
- **AND** the root remains valid only while that underlying storage lives

### Requirement: String to Path Conversion
The filesystem module SHALL provide functions to convert mutable null-terminated `char *` path buffers to Path structures. Parsing may rewrite separators and insert terminators in the buffer on success and SHALL leave the buffer and destination unchanged on failure; callers SHALL NOT pass string literals.

#### Scenario: Parse absolute Unix path
- **WHEN** `fun_path_from_string(char *path, OutputPath output)` is called on POSIX with mutable buffer "/home/user/documents/file.txt"
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` is NULL
- **AND** components = ["home", "user", "documents", "file.txt"]
- **AND** count = 4

#### Scenario: Parse relative path
- **WHEN** `fun_path_from_string(char *path, OutputPath output)` is called with mutable buffer "documents/file.txt"
- **THEN** the resulting Path has `is_absolute = false`
- **AND** `root` is NULL
- **AND** components = ["documents", "file.txt"]
- **AND** count = 2

#### Scenario: Parse path with dot components
- **WHEN** `fun_path_from_string(char *path, OutputPath output)` is called with mutable buffer "./documents/../file.txt"
- **THEN** the resulting Path has components = [".", "documents", "..", "file.txt"] (preserved, not normalized)
- **AND** normalization requires separate call to `fun_path_normalize(Path path, OutputPath output)`

#### Scenario: Parse path with multiple separators
- **WHEN** `fun_path_from_string(char *path, OutputPath output)` encounters repeated separators inside the component portion (after a complete root prefix on Windows, in a Windows relative path such as `dir//file` or `a\\b`, or anywhere on POSIX)
- **THEN** those repeated separators are treated as a single separator and no empty components are created
- **AND** on Windows leading `//` is a UNC root (not collapsed) and leading `///` (or `\\\`) is rejected as malformed per the rejection scenarios
- **AND** on POSIX leading `/` runs collapse (`///foo` -> `/foo`) and `\` is an ordinary component character
- **AND** `C:\\dir//file` yields root `C:` and components ["dir", "file"]

#### Scenario: Parse trailing separator
- **WHEN** `fun_path_from_string(char *path, OutputPath output)` is called with trailing separator
- **THEN** trailing separator is ignored
- **AND** components = ["home", "user"] (not ["home", "user", ""])

#### Scenario: Parse Windows absolute path
- **WHEN** `fun_path_from_string(char *path, OutputPath output)` is called on Windows with mutable buffer "C:/Users/Documents/file.txt"
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals canonical `C:` without a trailing separator
- **AND** components = ["Users", "Documents", "file.txt"]
- **AND** count = 3
- **AND** no component includes the drive

#### Scenario: Handle invalid input
- **WHEN** `fun_path_from_string(char *path, OutputPath output)` is called with NULL pointer
- **THEN** error is returned with `ERROR_CODE_NULL_POINTER`

#### Scenario: Handle empty string
- **WHEN** `fun_path_from_string(char *path, OutputPath output)` is called with empty mutable buffer
- **THEN** the resulting Path has count = 0
- **AND** `is_absolute = false`
- **AND** `root` is NULL

#### Scenario: Parse Windows backslash drive path and root-only drive path
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `C:\Users\Documents\file.txt` or `C:\`
- **THEN** the resulting Path has `is_absolute = true` and `root` equals `C:`
- **AND** for `C:\Users\Documents\file.txt` components = ["Users", "Documents", "file.txt"] and count = 3
- **AND** for `C:\` components count = 0

#### Scenario: Parse Windows UNC path into canonical root
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\server\share\dir\file.txt`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals `\\server\share`
- **AND** components = ["dir", "file.txt"]

#### Scenario: Parse forward-slash Windows UNC path and canonicalize in place
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `//server/share/dir/file.txt`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals `\\server\share` with backslash separators
- **AND** components = ["dir", "file.txt"]
- **AND** the separators inside the root portion of the mutable input buffer have been rewritten to `\`

#### Scenario: Parse Windows extended and device drive paths
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\?\C:\dir\file.txt` or `\\.\C:\dir\file.txt`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals `\\?\C:` for the extended path or `\\.\C:` for the device path
- **AND** components = ["dir", "file.txt"]
- **AND** the drive and prefix are preserved rather than dropped

#### Scenario: Parse Windows mixed separator spellings
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\server\share/dir`, `//server\share/dir/file`, `\\?\C:/dir`, or `//?/C:\dir`
- **THEN** the root is canonicalized to `\\server\share` or `\\?\C:` as applicable
- **AND** components split on either `/` or `\` as ["dir"] or ["dir", "file"] for the UNC forms and ["dir"] for the extended forms
- **AND** all forward-slash separators inside the root portion are rewritten to `\` in the mutable buffer

#### Scenario: Parse Windows non-letter drive-like prefix as relative
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `1:\foo` or `:\foo`
- **THEN** the resulting Path has `is_absolute = false` and `root` is NULL
- **AND** components = ["1:", "foo"] or [":", "foo"] respectively (only a single ASCII letter followed by `:` and a separator is a drive root)

#### Scenario: Parse Windows drive letter case preserved
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `c:\foo`
- **THEN** the resulting Path has `is_absolute = true`, `root = c:`, and components ["foo"]

#### Scenario: Parse forward-slash extended prefix and canonicalize in place
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `//?/C:/dir/file.txt`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals `\\?\C:`
- **AND** components = ["dir", "file.txt"]
- **AND** the separators inside the root portion of the mutable input buffer have been rewritten to `\`

#### Scenario: Parse Windows root-only extended and device drive paths
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\?\C:\` or `\\.\C:\`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals `\\?\C:` or `\\.\C:` respectively
- **AND** components count = 0

#### Scenario: Parse forward-slash device prefix and forward-slash extended UNC
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `//./C:/dir/file.txt` or `//?/UNC/server/share/dir/file.txt`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals `\\.\C:` for the device form or `\\?\UNC\server\share` for the extended UNC form
- **AND** the separators inside the root portion of the mutable input buffer have been rewritten to `\`
- **AND** components = ["dir", "file.txt"] for the device form and ["dir"] for the extended UNC form

#### Scenario: Parse Windows extended UNC path and root-only extended UNC
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\?\UNC\server\share\dir`, root-only `\\?\UNC\server\share`, `\\?\UNC\server\share\`, or `//?/UNC/server/share/`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals `\\?\UNC\server\share`
- **AND** components = ["dir"] for the first form and count = 0 for all root-only forms (trailing separator allowed and not part of canonical root; forward-slash root bytes canonicalized to `\` in the mutable buffer)

#### Scenario: Parse Windows rooted path without explicit root
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\foo\bar` or `/foo/bar`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` is NULL
- **AND** components = ["foo", "bar"]

#### Scenario: Parse Windows root-only UNC without trailing separator
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\server\share`, `//server/share`, `\\server\share\`, or `//server/share/`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` equals `\\server\share` (no trailing separator)
- **AND** components count = 0
- **AND** forward-slash root bytes are rewritten to `\` in the mutable buffer on success

#### Scenario: Parse Windows root-only drive path and rootless path
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `C:\`, `C:/`, `\`, or `/`
- **THEN** for drive forms the resulting Path has `is_absolute = true`, `root = C:`, and components count = 0
- **AND** for rootless forms `\` or `/` the Path has `is_absolute = true`, `root = NULL`, and components count = 0

#### Scenario: Parse Windows drive-relative paths as relative components
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `C:`, `C:foo`, or `C:dir\file`
- **THEN** the resulting Path has `is_absolute = false`
- **AND** `root` is NULL
- **AND** `C:` and `C:foo` yield components = ["C:"] and ["C:foo"] with count = 1
- **AND** `C:dir\file` yields components = ["C:dir", "file"] with count = 2
- **AND** no drive-root or drive-relative cwd resolution is applied

#### Scenario: Parse POSIX double-slash path as ordinary absolute path
- **WHEN** `fun_path_from_string` is called on POSIX with mutable buffer `//tmp/x`
- **THEN** the resulting Path has `is_absolute = true`
- **AND** `root` is NULL
- **AND** components = ["tmp", "x"]
- **AND** the path is not interpreted as a UNC path

#### Scenario: Parse POSIX drive-like and backslash-containing paths
- **WHEN** `fun_path_from_string` is called on POSIX with mutable buffer `C:/foo`, `C:\foo`, `\\server`, `/tmp/dir\name`, or `dir\name`
- **THEN** only `/` is treated as a separator and `\` is an ordinary filename character
- **AND** `C:/foo` is relative with `root = NULL` and components = ["C:", "foo"]
- **AND** `C:\foo` is relative with `root = NULL` and components = ["C:\foo"] (count 1)
- **AND** `\\server` is relative with `root = NULL` and components = ["\\server"] (count 1), not a malformed Windows UNC prefix
- **AND** `/tmp/dir\name` is absolute with `root = NULL` and components = ["tmp", "dir\name"]
- **AND** `dir\name` is relative with `root = NULL` and components = ["dir\name"]

#### Scenario: Parse POSIX leading separator run collapses
- **WHEN** `fun_path_from_string` is called on POSIX with mutable buffer `///foo` or `////tmp/x`
- **THEN** leading separators collapse to a single `/` and the Path is absolute with `root = NULL`
- **AND** `///foo` yields components ["foo"] and renders `/foo`
- **AND** `////tmp/x` yields components ["tmp", "x"] and renders `/tmp/x`

#### Scenario: Reject incomplete Windows UNC prefixes
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\server`, `\\server\`, `\\`, `\\?\UNC`, `\\?\UNC\`, `\\?\UNC\server`, `\\?\UNC\server\`, `//server`, `//`, `//?/UNC`, `//?/UNC/server`, `//?/UNC/server/`, `//?/UNC/`, `\\server\\share`, `\\?\UNC\\share`, `\\\`, or `///`
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it writes nothing to the destination Path, leaving components, count, is_absolute, capacity and root unchanged
- **AND** it leaves the mutable input buffer unchanged

#### Scenario: Reject incomplete Windows extended or device prefixes
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\?\`, `\\.\`, `\\?\C:`, `\\.\C:`, `//?/`, `//./`, `//?/C:`, `//./C:`, `\\.\UNC`, `\\.\UNC\`, `\\.\UNC\server`, `\\.\UNC\server\`, `\\.\UNC\server\share`, `//./UNC/server`, `//./UNC/server/`, `//./UNC/server/share`, or `//./UNC/`
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it writes nothing to the destination Path, leaving components, count, is_absolute, capacity and root unchanged
- **AND** it leaves the mutable input buffer unchanged

#### Scenario: Reject non-letter extended and device drive prefixes
- **WHEN** `fun_path_from_string` is called on Windows with mutable buffer `\\?\1:\foo`, `//?/1:/foo`, `\\.\1:\foo`, `//./1:/foo`, `\\?\1:`, `//?/1:`, `\\.\1:`, or `//./1:`
- **THEN** it returns `ERROR_CODE_PATH_INVALID` (extended/device drives require a single ASCII letter after the prefix)
- **AND** destination Path and mutable input buffer remain unchanged

#### Scenario: Root points into mutable input buffer
- **WHEN** `fun_path_from_string` succeeds with an explicit root
- **THEN** `root` points into the mutable input buffer passed to the function

### Requirement: Path to String Conversion
The filesystem module SHALL provide functions to convert Path structures back to null-terminated strings with platform-appropriate separators and explicit roots.

#### Scenario: Convert to Unix-style string
- **WHEN** `fun_path_to_string(Path path, OutputString output, size_t buffer_size)` is called on POSIX platform with an absolute Path whose `root` is NULL
- **THEN** components are joined with `/` separator
- **AND** absolute paths start with `/`

#### Scenario: Convert to Windows-style string
- **WHEN** `fun_path_to_string(Path path, OutputString output, size_t buffer_size)` is called on Windows platform
- **THEN** components are joined with `\` separator
- **AND** absolute paths render an explicit root or the resolved current root before the components

#### Scenario: Convert relative path
- **WHEN** `fun_path_to_string(Path path, OutputString output, size_t buffer_size)` is called with relative Path
- **THEN** output string does not start with separator
- **AND** components are joined with platform separator

#### Scenario: Handle empty Path
- **WHEN** `fun_path_to_string(Path path, OutputString output, size_t buffer_size)` is called with a relative Path where count = 0, `is_absolute = false` and `root` is NULL
- **THEN** output is the current directory indicator `.`

#### Scenario: Buffer size validation
- **WHEN** `fun_path_to_string(Path path, OutputString output, size_t buffer_size)` output buffer is too small
- **THEN** error is returned with `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** no partial data is written to buffer

#### Scenario: Render Windows explicit drive root and components
- **WHEN** `fun_path_to_string` is called on Windows with Path root `C:` and components ["Users", "Temp"]
- **THEN** output is `C:\Users\Temp`
- **AND** when the same Path has zero components the output is `C:\`

#### Scenario: Render Windows UNC root and components
- **WHEN** `fun_path_to_string` is called on Windows with Path root `\\server\share` and components ["dir", "file"]
- **THEN** output is `\\server\share\dir\file`
- **AND** when the same Path has zero components the output is `\\server\share\`

#### Scenario: Render Windows extended UNC root and components
- **WHEN** `fun_path_to_string` is called on Windows with Path root `\\?\UNC\server\share` and components ["dir"]
- **THEN** output is `\\?\UNC\server\share\dir`
- **AND** when the same Path has zero components the output is `\\?\UNC\server\share\`

#### Scenario: Render Windows extended and device roots
- **WHEN** `fun_path_to_string` is called on Windows with Path root `\\?\C:` or `\\.\C:` and components ["dir"]
- **THEN** output is `\\?\C:\dir` or `\\.\C:\dir` respectively
- **AND** the extended or device prefix and drive are preserved
- **AND** when the same Path has zero components the output is exactly `\\?\C:\` or `\\.\C:\` respectively

#### Scenario: Render rootless Windows rooted path under drive cwd
- **WHEN** `fun_path_to_string` is called on Windows with an absolute Path that has root NULL and components ["foo", "bar"] while the current directory is on drive `C:`
- **THEN** the current root resolves to `C:`
- **AND** output is `C:\foo\bar`
- **AND** with zero components the rootless absolute Path renders `C:\`

#### Scenario: Render rootless Windows rooted path under UNC cwd
- **WHEN** `fun_path_to_string` is called on Windows with an absolute Path that has root NULL and components ["foo"] while the current directory is a UNC directory on `\\server\share`
- **THEN** the current root resolves to `\\server\share`
- **AND** output is `\\server\share\foo`
- **AND** with zero components the rootless absolute Path renders `\\server\share\`

#### Scenario: Unresolvable current root fails without partial output
- **WHEN** `fun_path_to_string` is called with a rootless absolute Windows Path and the current drive or UNC root cannot be determined
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it writes no partial path data to the buffer

#### Scenario: Root prefix counts toward buffer size
- **WHEN** `fun_path_to_string` is called with an explicit root and a buffer too small for the root, separator, components and terminator
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes no partial path data to the buffer

#### Scenario: Root prefix buffer boundary exact fit and one byte short
- **WHEN** `fun_path_to_string` on Windows renders root `C:` with component `dir` (`C:\dir`, six characters plus terminator) into a buffer of exactly seven bytes versus a buffer of six bytes
- **THEN** the seven-byte buffer succeeds with `C:\dir`
- **AND** the six-byte buffer returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** the too-small buffer is left with no partial path data

#### Scenario: Empty absolute Path with NULL components
- **WHEN** `fun_path_to_string` is called with a Path whose count is 0 and `components` is NULL
- **THEN** a relative rootless Path renders `.`
- **AND** a POSIX absolute rootless Path renders `/`
- **AND** an absolute Path with explicit root `C:` renders `C:` followed by the platform separator (`C:\` on Windows, `C:/` where `/` is the separator)
- **AND** a Windows rootless absolute Path renders the resolved current root followed by a separator

#### Scenario: Render root-only POSIX absolute path
- **WHEN** `fun_path_to_string` is called on POSIX with an absolute Path that has root NULL and zero components
- **THEN** output is `/`

#### Scenario: Render POSIX double-slash path with single leading slash
- **WHEN** `fun_path_to_string` is called on POSIX with an absolute Path parsed from `//tmp/x`
- **THEN** output is `/tmp/x`

### Requirement: Path Join Operation
The filesystem module SHALL provide function to join two Paths into a single Path, preserving the base root and absoluteness.

#### Scenario: Join base and relative paths
- **WHEN** `fun_path_join(Path base, Path relative, OutputPath output)` is called
- **THEN** output contains all components from base followed by components from relative
- **AND** output.is_absolute = base.is_absolute

#### Scenario: Join with dot-dot component
- **WHEN** relative path contains `..` component
- **THEN** `..` removes the last component from base (if any exists)
- **AND** if base is an empty relative base, `..` is preserved in output
- **AND** if base is root-only absolute, `..` is discarded (cannot escape root) per the root-only absolute base scenario

#### Scenario: Join dot-dot onto root-only absolute base is discarded
- **WHEN** base Path has count = 0, `is_absolute = true` and root `C:`, `\\server\share`, root NULL (Windows rootless absolute `\` or POSIX `/`), and relative Path is `..`
- **THEN** `..` cannot escape the root and is discarded
- **AND** output has count = 0, preserves base root/absoluteness and renders base root plus platform separator (for example `C:\` on Windows, `C:/` where `/` is separator, `\\server\share\` on Windows, POSIX `/`, or Windows resolved current root plus separator for rootless absolute base)

#### Scenario: Join with dot component
- **WHEN** relative path contains `.` component
- **THEN** `.` is ignored (current directory, no effect on output)

#### Scenario: Join empty relative path
- **WHEN** relative Path has count = 0
- **THEN** output equals base (copy of base components)

#### Scenario: Join empty base path
- **WHEN** base Path has count = 0 and is a relative rootless Path
- **THEN** output equals relative (copy of relative components) and remains relative
- **AND** for an empty absolute root-only base, output tail components come from relative while output root and `is_absolute` come from base per the empty absolute base scenario

#### Scenario: Join empty absolute base preserves base root
- **WHEN** base Path has count = 0, is_absolute = true and root `C:`, and relative Path has components ["foo"]
- **THEN** output has root `C:`, is_absolute = true and components ["foo"]
- **AND** rendering output yields `C:` plus platform separator plus `foo` (`C:\foo` on Windows, `C:/foo` where `/` is separator) rather than a relative rootless path

### Requirement: Path Normalize Operation
The filesystem module SHALL provide function to normalize a Path by resolving `.` and `..` components while preserving its root.

#### Scenario: Normalize path with dot components
- **WHEN** `fun_path_normalize(Path path, OutputPath output)` is called with `.` components
- **THEN** all `.` components are removed from output

#### Scenario: Normalize path with dot-dot components
- **WHEN** `fun_path_normalize(Path path, OutputPath output)` is called with `..` components
- **THEN** each `..` removes preceding component (if exists)
- **AND** `..` that would go before root are removed (cannot escape root)

#### Scenario: Normalize already clean path
- **WHEN** `fun_path_normalize(Path path, OutputPath output)` is called with path having no `.` or `..`
- **THEN** output is identical to input

#### Scenario: Normalize empty path
- **WHEN** `fun_path_normalize(Path path, OutputPath output)` is called with Path where count = 0
- **THEN** output is empty path (no error), preserving input `root` and `is_absolute`

#### Scenario: Normalize preserves root
- **WHEN** `fun_path_normalize` is called with Path root `\\server\share` and components ["a", "..", "b"]
- **THEN** output has root `\\server\share`, is_absolute = true and components ["b"]

### Requirement: Path Parent Extraction
The filesystem module SHALL provide function to extract parent directory from a Path while preserving its root and absoluteness.

#### Scenario: Get parent of nested path
- **WHEN** `fun_path_get_parent(Path path, OutputPath output)` is called with Path having multiple components
- **THEN** output contains all components except the last
- **AND** output.count = path.count - 1

#### Scenario: Get parent of single component
- **WHEN** `fun_path_get_parent(Path path, OutputPath output)` is called with Path having one component
- **THEN** output has count = 0 (empty path)

#### Scenario: Get parent of root path
- **WHEN** `fun_path_get_parent(Path path, OutputPath output)` is called with absolute Path having one component
- **THEN** output is absolute path with count = 0 (represents root)

#### Scenario: Get parent of empty path
- **WHEN** `fun_path_get_parent(Path path, OutputPath output)` is called with Path where count = 0
- **THEN** it succeeds with output count = 0, preserving input `is_absolute` and `root` (root-only `C:` renders `C:` plus platform separator; relative rootless stays relative)
- **AND** no error is returned

#### Scenario: Parent of rooted child preserves root
- **WHEN** `fun_path_get_parent` is called with absolute Path root `C:` and components ["foo"]
- **THEN** output has count = 0, is_absolute = true and root `C:`
- **AND** rendering output yields `C:` plus platform separator (`C:\` on Windows, `C:/` where `/` is separator; root preserved, not a rootless absolute path)

### Requirement: Path Filename Extraction
The filesystem module SHALL provide function to extract filename (last component) from a Path while preserving its root and absoluteness.

#### Scenario: Get filename from path
- **WHEN** `fun_path_get_filename(Path path, OutputPath output)` is called with Path having at least one component
- **THEN** output contains only the last component
- **AND** output.count = 1

#### Scenario: Get filename from single component
- **WHEN** `fun_path_get_filename(Path path, OutputPath output)` is called with Path having one component
- **THEN** output equals input (single component is the filename)

#### Scenario: Get filename from empty path
- **WHEN** `fun_path_get_filename(Path path, OutputPath output)` is called with Path where count = 0
- **THEN** it succeeds with output count = 0, preserving input `is_absolute` and `root` (root-only `C:` preserves root `C:`; relative rootless stays relative)
- **AND** no error is returned

#### Scenario: Filename extraction preserves root and absoluteness
- **WHEN** `fun_path_get_filename` is called with absolute Path root `C:` and components ["dir", "file.txt"]
- **THEN** output has count = 1, is_absolute = true, root `C:` and component "file.txt"

### Requirement: Path Component Access
The filesystem module SHALL provide functions to access individual Path components, rejecting inconsistent, root-invalid, or NULL-components Paths as described in Path Consistency Validation.

#### Scenario: Get component by index
- **WHEN** `fun_path_get_component(Path path, size_t index)` is called with valid index
- **THEN** the component string at that index is returned
- **AND** 0 <= index < path.count

#### Scenario: Access invalid component index
- **WHEN** `fun_path_get_component(Path path, size_t index)` is called with index >= path.count
- **THEN** NULL is returned or error code indicates out of bounds

#### Scenario: Get component count
- **WHEN** `fun_path_component_count(Path path)` is called
- **THEN** the number of components is returned as size_t

#### Scenario: Component access rejects inconsistent, root-invalid, or NULL-components Paths
- **WHEN** `fun_path_get_component` is called with a Path whose `components == NULL`, `count > capacity`, or invalid root shape even when `count <= capacity`
- **THEN** NULL is returned instead of dereferencing components

#### Scenario: Component count reports zero for inconsistent, root-invalid, or NULL-components Paths
- **WHEN** `fun_path_component_count` is called with a Path whose `components == NULL` (including count 0), `count > capacity`, or invalid root shape even when `count <= capacity`
- **THEN** 0 is returned

### Requirement: Path Validation
The filesystem module SHALL provide function to validate Path structure, including component array shape and root structural invariants.

#### Scenario: Validate well-formed Path
- **WHEN** `fun_path_is_valid(Path path)` is called with properly constructed Path
- **THEN** true is returned
- **AND** all components are non-NULL
- **AND** all components are non-empty strings

#### Scenario: Validate Path with NULL component
- **WHEN** `fun_path_is_valid(Path path)` is called with Path containing NULL in components array
- **THEN** false is returned

#### Scenario: Validate Path with empty component
- **WHEN** `fun_path_is_valid(Path path)` is called with Path containing empty string component
- **THEN** false is returned

#### Scenario: Validate Path whose count exceeds capacity
- **WHEN** `fun_path_is_valid(Path path)` is called with `count` greater than `capacity`
- **THEN** false is returned

#### Scenario: Validate Path with NULL components array
- **WHEN** `fun_path_is_valid(Path path)` is called with `components == NULL`
- **THEN** false is returned, including when `count == 0` and `capacity == 0`

#### Scenario: Validate Path with invalid root invariants
- **WHEN** `fun_path_is_valid` is called with a Path whose non-NULL root has `is_absolute = false`, is empty, or ends with `/` or `\`
- **THEN** false is returned even when components and capacity are otherwise valid

#### Scenario: Validate Path with valid root
- **WHEN** `fun_path_is_valid` is called with a Path whose root is NULL or a structurally valid non-empty root without trailing separator (canonical or non-canonical) and `is_absolute = true` when root is non-NULL
- **THEN** true is returned when components are valid and count <= capacity

### Requirement: Filesystem Module Path Parameters
The filesystem module SHALL accept Path type instead of String for all path parameters.

#### Scenario: Create directory with Path
- **WHEN** `fun_filesystem_create_directory(Path path)` is called
- **THEN** the directory is created at the location specified by Path
- **AND** Path is converted to native string for system call

#### Scenario: Remove directory with Path
- **WHEN** `fun_filesystem_remove_directory(Path path)` is called
- **THEN** the directory is removed if empty
- **AND** Path is converted to native string for system call

#### Scenario: List directory with Path
- **WHEN** `fun_filesystem_list_directory(Path path, Memory output)` is called
- **THEN** directory contents are listed
- **AND** Path is converted to native string for system call

### Requirement: Path Component Capacity
A Path SHALL record the number of pointer slots in its components array in `capacity`. Every path-producing operation SHALL validate its input Path (where present), measure the result, and write it only when it fits; otherwise it SHALL return `ERROR_CODE_BUFFER_TOO_SMALL` and leave the destination Path and the mutable input of `fun_path_from_string()` unchanged. A capacity of zero means no writable slots. A destination's `count` is ignored.

#### Scenario: Path longer than the component capacity
- **WHEN** a path conversion needs more components than the destination's `capacity`
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes no component pointer into the destination array
- **AND** it leaves the mutable input of `fun_path_from_string()` unchanged

#### Scenario: Join longer than the component capacity
- **WHEN** `fun_path_join()` is given a base and relative path whose combined result exceeds the output's `capacity`
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes no component pointer into the output array

#### Scenario: Normalize exceeds capacity
- **WHEN** normalization produces more components than the output's `capacity`
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes no component pointer into the output array

#### Scenario: Parent exceeds capacity
- **WHEN** parent extraction would write more components than the output's `capacity`
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes no component pointer into the output array

#### Scenario: Filename with zero capacity
- **WHEN** filename extraction is asked to write the single filename and the output's `capacity` is zero
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes no component pointer into the output array

#### Scenario: Result exactly fills capacity
- **WHEN** a path-producing operation produces exactly `capacity` components
- **THEN** it returns success and writes all of them

#### Scenario: Zero capacity
- **WHEN** a destination Path has `capacity == 0` and the result has at least one component
- **THEN** the operation returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** the destination's components pointer is not examined, whether it is NULL or non-NULL
- **AND** a destination whose result is empty succeeds with `count == 0`

#### Scenario: Destination without component storage
- **WHEN** a destination Path has `components == NULL` and `capacity > 0`
- **THEN** the operation returns `ERROR_CODE_NULL_POINTER`
- **AND** it writes no component pointer

#### Scenario: Destination count is ignored
- **WHEN** a destination Path has valid storage and `capacity`, and its `count` is larger than `capacity`
- **THEN** the operation treats it as an output, succeeds when the result fits, and overwrites `count` with the result count

#### Scenario: Internal callers size their arrays from the constant
- **WHEN** library code declares a Path component array for a conversion or join
- **THEN** it sets `capacity` to the number of pointer slots in that array
- **AND** a compile-time assertion matches `capacity` to the array element count when the array size comes from a shared constant

### Requirement: Path Consistency Validation
The filesystem module SHALL reject a Path whose `count` exceeds its `capacity` or whose root violates structural root invariants before dereferencing any component. ErrorResult-returning converters reject a non-empty **input** Path with `components == NULL` first with `ERROR_CODE_NULL_POINTER`; otherwise an inconsistent or root-invalid input Path returns `ERROR_CODE_PATH_INVALID`. Validation returns `false` and component access returns NULL / count 0 for the same shapes.

#### Scenario: Path to string rejects inconsistent Path
- **WHEN** `fun_path_to_string()` receives a Path with `count` greater than `capacity`
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it does not dereference any component

#### Scenario: Producer rejects inconsistent input
- **WHEN** join, normalize, parent or filename extraction receives an input Path with `count` greater than `capacity`
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it writes nothing to the destination Path

#### Scenario: Component access rejects inconsistent Path
- **WHEN** `fun_path_get_component()` receives a Path with `count` greater than `capacity`, or with `components == NULL`
- **THEN** it returns NULL instead of dereferencing the component array

#### Scenario: Component count reports zero for inconsistent Path
- **WHEN** `fun_path_component_count()` receives a Path with `count` greater than `capacity`
- **THEN** 0 is returned

#### Scenario: NULL components takes precedence
- **WHEN** a non-empty input Path has `components == NULL` together with `count` greater than `capacity`
- **THEN** an ErrorResult-returning operation returns `ERROR_CODE_NULL_POINTER`, not `ERROR_CODE_PATH_INVALID`

#### Scenario: Directory and file operations reject inconsistent Path
- **WHEN** create-directory, remove-directory, list-directory, create-file, file-exists, directory-exists, path-exists, file-size or walk-init receives a Path with `count` greater than `capacity`
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** it does not pass the Path to the platform layer

#### Scenario: Native path string buffer too small
- **WHEN** create-directory, remove-directory, list-directory or create-file cannot fit the native path string into its internal buffer
- **THEN** it returns the existing `ERROR_CODE_PATH_TOO_LONG`
- **AND** conversion through `fun_path_to_string()`, used by file-exists, directory-exists, path-exists, file-size and walk-init, keeps returning `ERROR_CODE_BUFFER_TOO_SMALL` for the same condition

#### Scenario: Root-invalid Path rejected by converters and operations
- **WHEN** `fun_path_to_string`, join, normalize, parent, filename, create-directory, remove-directory, list-directory, create-file, file-exists, directory-exists, path-exists, file-size or walk-init receives a Path with a non-NULL root and invalid root shape (relative, empty, or trailing separator) within capacity
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** no destination is written and the platform layer is not called

#### Scenario: Component access and count reject root-invalid Path
- **WHEN** `fun_path_get_component` or `fun_path_component_count` receives a Path with invalid root shape even though `count <= capacity`
- **THEN** `fun_path_get_component` returns NULL and `fun_path_component_count` returns 0

#### Scenario: Component count reports zero for NULL components
- **WHEN** `fun_path_component_count` receives a Path with `components == NULL` (even when count <= capacity, including count 0)
- **THEN** 0 is returned

### Requirement: Bounded Const String Conversion
The filesystem module SHALL provide a const-string to Path conversion that copies through a caller-provided scratch buffer and SHALL fail instead of truncating. Converted components and any `root` pointer point into that scratch buffer and remain valid only while it lives.

#### Scenario: Path fits the scratch buffer
- **WHEN** `fun_path_from_cstr()` is called with a path, including its terminator, that fits within `buf_size`
- **THEN** it copies the whole path and converts it with the same rules as string-to-Path conversion
- **AND** every produced component points inside the scratch buffer

#### Scenario: Zero-sized scratch buffer
- **WHEN** `fun_path_from_cstr()` is called with `buf_size == 0`
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes nothing to the scratch buffer

#### Scenario: Path does not fit the scratch buffer
- **WHEN** the path, including its terminator, does not fit within `buf_size`
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes nothing to the scratch buffer
- **AND** it does not convert a silently truncated path

#### Scenario: Failure after the copy succeeds
- **WHEN** the copied path cannot be converted into the destination Path (malformed Windows UNC/extended/device prefix, component capacity exhausted, or the destination declares `components == NULL` with `capacity > 0`), following the Validation Error Precedence ordering when more than one violation applies
- **THEN** it returns `ERROR_CODE_PATH_INVALID`, `ERROR_CODE_BUFFER_TOO_SMALL`, or `ERROR_CODE_NULL_POINTER` as applicable
- **AND** it writes nothing to the destination Path, leaving components, count, is_absolute, capacity and root unchanged
- **AND** the scratch buffer contains exactly the copied path bytes and no in-place root canonicalization is performed on failure

#### Scenario: Root pointer uses the scratch buffer lifetime
- **WHEN** `fun_path_from_cstr()` succeeds on a path with an explicit root
- **THEN** the resulting `root` pointer points inside the caller-provided scratch buffer
- **AND** the root is valid only while that scratch buffer content lives
- **AND** reusing or releasing the scratch buffer invalidates the root pointer

#### Scenario: Success canonicalizes forward-slash root in scratch buffer
- **WHEN** `fun_path_from_cstr()` is called on Windows with `//?/C:/dir` and a sufficient scratch buffer
- **THEN** conversion succeeds with `root = \\?\C:` and components ["dir"]
- **AND** the root separators in the scratch buffer have been rewritten to `\` in place and the Path components/root point inside that scratch buffer

### Requirement: Hand-built Path Root Invariants
A hand-built Path SHALL satisfy structural root invariants: a non-NULL `root` requires `is_absolute = true`, is non-empty, and has no trailing `/` or `\`. Library-produced Paths additionally use canonical parsed root forms. Invalid root shapes make a Path invalid and are rejected with `ERROR_CODE_PATH_INVALID`; structurally valid non-NULL root text (canonical or not) is rendered verbatim without normalization.

#### Scenario: Non-NULL root on a relative Path is invalid
- **WHEN** a Path has a non-NULL `root` and `is_absolute = false`
- **THEN** `fun_path_is_valid` returns false
- **AND** `fun_path_to_string`, directory operations, join, normalize, parent, filename and walk init return `ERROR_CODE_PATH_INVALID`
- **AND** the destination Path and the filesystem are left unchanged

#### Scenario: Root with trailing separator is invalid
- **WHEN** a Path has `is_absolute = true` and a non-empty `root` ending in `/` or `\`
- **THEN** `fun_path_is_valid` returns false
- **AND** render, I/O, producer and walk operations return `ERROR_CODE_PATH_INVALID` without writing output or calling the platform

#### Scenario: Empty root string is invalid
- **WHEN** a Path has a non-NULL empty `root` string
- **THEN** `fun_path_is_valid` returns false
- **AND** render, I/O, producer and walk operations return `ERROR_CODE_PATH_INVALID` without writing output or calling the platform

#### Scenario: Structurally valid root text is rendered verbatim
- **WHEN** a hand-built Path has `is_absolute = true` and a non-empty root without a trailing separator, whether canonical (`C:`, `\\server\share`) or non-canonical text satisfying the structural invariants
- **THEN** `fun_path_to_string` emits that root text verbatim followed by the platform separator and components
- **AND** the library does not re-case, normalize or validate the root's internal text beyond the structural invariants

### Requirement: Path Root Propagation Through Operations
Path-producing operations SHALL copy the input root into a successful result (from `base` for join) and preserve `is_absolute`; root pointers are borrowed from the source, not allocated. On any error the destination root and `is_absolute` SHALL remain unchanged along with the component array.

#### Scenario: Join copies base root
- **WHEN** `fun_path_join` joins a base Path with root `C:` and a relative Path
- **THEN** the output Path root equals `C:` and `is_absolute` equals base.is_absolute

#### Scenario: Normalize preserves root
- **WHEN** `fun_path_normalize` normalizes a Path with root `\\server\share`
- **THEN** the output Path root equals `\\server\share` and `is_absolute` equals the input value

#### Scenario: Parent extraction preserves root
- **WHEN** `fun_path_get_parent` extracts the parent of a Path with root `\\?\C:`
- **THEN** the output Path root equals `\\?\C:` and `is_absolute` equals the input value

#### Scenario: Filename extraction preserves root
- **WHEN** `fun_path_get_filename` extracts the filename of an absolute Path with root `C:`
- **THEN** the output Path root equals `C:` and `is_absolute` equals the input value

#### Scenario: Root pointer inherited without allocation
- **WHEN** join, normalize, parent or filename produces a Path from an input with a non-NULL root
- **THEN** the output root points to the same storage as the input root
- **AND** the operation performs no allocation for the root

#### Scenario: Capacity or validation failure leaves root unchanged
- **WHEN** any path-producing operation fails with `ERROR_CODE_BUFFER_TOO_SMALL` or `ERROR_CODE_PATH_INVALID`
- **THEN** the destination Path root and `is_absolute` remain unchanged
- **AND** no component pointer is written to the destination array

### Requirement: Validation Error Precedence
Validation SHALL apply one order: required non-destination API pointers; input Path errors (NULL components per operation, then root invariants/count>capacity); operation format/root-resolution; then destination contract: capacity == 0 first (empty result succeeds, non-empty returns `ERROR_CODE_BUFFER_TOO_SMALL` without examining components pointer), then components == NULL only when capacity > 0 (`ERROR_CODE_NULL_POINTER`), then result_count > capacity (`ERROR_CODE_BUFFER_TOO_SMALL`).

#### Scenario: Non-empty NULL components precedence over invalid root and count
- **WHEN** a non-empty Path (`count > 0`) has `components == NULL` together with a non-NULL root and `is_absolute = false`, or count greater than capacity
- **THEN** renderers, converters and producers return `ERROR_CODE_NULL_POINTER` first
- **AND** directory, create-file and walk operations return `ERROR_CODE_NULL_POINTER` first for any `components == NULL` Path (including count 0)
- **AND** no destination or filesystem change occurs

#### Scenario: Count zero with NULL components and invalid root
- **WHEN** `fun_path_to_string` is called with count = 0, `components == NULL`, and a root structural invariant violation (non-NULL root with `is_absolute = false`, empty root, or trailing separator)
- **THEN** the root invariant check applies and it returns `ERROR_CODE_PATH_INVALID`
- **AND** no output is written
- **AND** the same count = 0 Path with a valid explicit absolute root `C:` renders `C:` plus platform separator instead of returning `ERROR_CODE_NULL_POINTER` or `ERROR_CODE_PATH_INVALID`

#### Scenario: Root invariants and consistency precedence over operation format/capacity
- **WHEN** a non-empty input Path with non-NULL components has count greater than capacity or an invalid root invariant shape (non-NULL root with `is_absolute = false`, empty, or trailing separator)
- **THEN** it returns `ERROR_CODE_PATH_INVALID` before computing result capacity or rendering output
- **AND** destination Path and filesystem remain unchanged

#### Scenario: Destination capacity zero precedes destination components pointer
- **WHEN** a path producer receives a destination Path with `capacity == 0` and `components == NULL`
- **THEN** a non-empty result returns `ERROR_CODE_BUFFER_TOO_SMALL` without examining the destination components pointer
- **AND** an empty result succeeds with count = 0 and no write to the destination array
- **AND** when destination capacity > 0 with `components == NULL` it returns `ERROR_CODE_NULL_POINTER`

#### Scenario: Malformed prefix precedes destination capacity in parsing
- **WHEN** `fun_path_from_string` is called on Windows with a malformed Windows prefix such as `\\server` and a destination Path whose capacity is zero
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** the destination Path and mutable input buffer are unchanged

#### Scenario: Unresolved current root precedes render buffer size
- **WHEN** `fun_path_to_string` is called with a rootless absolute Windows Path, forced current-root failure, and a buffer too small for its components
- **THEN** it returns `ERROR_CODE_PATH_INVALID`
- **AND** no partial output is written
