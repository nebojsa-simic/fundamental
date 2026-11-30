# Spec Delta

## ADDED Requirements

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