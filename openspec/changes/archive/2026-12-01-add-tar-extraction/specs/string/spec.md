# Spec Delta

## ADDED Requirements

### Requirement: Length-carrying string view
The system SHALL provide a `StringWithLength` value type that stores an explicit
length first and a `String` data pointer second, where the referenced bytes are
not required to be NUL-terminated and the length is authoritative.

#### Scenario: Non-terminated bytes
- **WHEN** a `StringWithLength` references bytes that are not NUL-terminated
- **THEN** reading exactly `length` bytes yields the complete value

#### Scenario: C string compatibility
- **WHEN** a `StringWithLength` references a NUL-terminated C string
- **THEN** the data pointer can be used directly as a `String` and the length matches the string length