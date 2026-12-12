# Spec Delta

## MODIFIED Requirements

### Requirement: Path Type Definition
The filesystem module SHALL define a Path type that represents file system paths as arrays of string components without platform-specific separators.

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
- **THEN** each component is a single directory or filename without separators
- **AND** components do not contain `/`, `\`, `.`, or `..` as values (these are structural, not components)

### Requirement: Path Validation
The filesystem module SHALL provide function to validate Path structure.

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

## ADDED Requirements

### Requirement: Path Consistency Validation
The filesystem module SHALL reject a Path whose `count` exceeds its `capacity` before dereferencing any component. ErrorResult-returning converters reject a non-empty **input** Path with `components == NULL` first with `ERROR_CODE_NULL_POINTER`; otherwise an inconsistent input Path returns `ERROR_CODE_PATH_INVALID`. Validation returns `false` and component access returns NULL for the same shapes.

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

### Requirement: Bounded Const String Conversion
The filesystem module SHALL provide a const-string to Path conversion that copies through a caller-provided scratch buffer and SHALL fail instead of truncating. Converted components point into that scratch buffer and remain valid only while it lives.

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
- **WHEN** the copied path cannot be converted into the destination Path (component capacity exhausted, or the destination declares `components == NULL` with `capacity > 0`)
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL` or `ERROR_CODE_NULL_POINTER` respectively
- **AND** it writes nothing to the destination Path
- **AND** the scratch buffer may contain the copied path