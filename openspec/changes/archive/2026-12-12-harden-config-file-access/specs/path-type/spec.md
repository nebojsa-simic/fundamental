# Spec Delta

## ADDED Requirements

### Requirement: Path Component Capacity
String-to-Path conversion and path join SHALL never write more than
`FUN_PATH_MAX_COMPONENTS` (256) component pointers into the destination
`Path`, and SHALL fail with `ERROR_CODE_BUFFER_TOO_SMALL` instead of
writing past that limit. The capacity SHALL be a single named constant
shared by the implementation and its callers.

#### Scenario: Path longer than the component capacity
- **WHEN** `fun_path_from_cstr()` parses a path with 257 or more components
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes no more than `FUN_PATH_MAX_COMPONENTS` pointers into the destination array

#### Scenario: Join longer than the component capacity
- **WHEN** `fun_path_join()` is given a base and relative path whose combined component count exceeds `FUN_PATH_MAX_COMPONENTS`
- **THEN** it never writes past `FUN_PATH_MAX_COMPONENTS` entries in the output array

#### Scenario: Internal callers size their arrays from the constant
- **WHEN** library code declares a `Path` component array for a conversion or join
- **THEN** its size is `FUN_PATH_MAX_COMPONENTS` (plus one for a join output)
- **AND** the declaration is protected by a compile-time assertion