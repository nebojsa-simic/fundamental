# Spec Delta

## ADDED Requirements

### Requirement: Iterate HashMap Entries

The HashMap module SHALL provide `fun_hashmap_for_each()` to visit every stored
entry in unspecified order. The visitor SHALL receive pointers to the map's
stored key and value slots plus `context`, which SHALL be forwarded unchanged.
Returning `false` from the visitor SHALL stop the walk, and stopping early SHALL
NOT be an error.

#### Scenario: Visit every entry

- **WHEN** a map contains several entries and `fun_hashmap_for_each()` is called
- **THEN** the visitor is called once per entry in unspecified order
- **AND** each callback receives pointers to the stored key and value slots
- **AND** the function returns `ERROR_CODE_NO_ERROR`

#### Scenario: Stop early without error

- **WHEN** the visitor returns `false` for an entry
- **THEN** no later entries are visited
- **AND** the function returns `ERROR_CODE_NO_ERROR`

#### Scenario: Forward the caller context

- **WHEN** a `context` pointer is passed to `fun_hashmap_for_each()`
- **THEN** every visitor invocation receives that same pointer
- **AND** a NULL context is passed through as NULL

### Requirement: HashMap Walk Safety

`fun_hashmap_for_each()` SHALL return `ERROR_CODE_NULL_POINTER` when the map or
visitor is NULL. Callers MUST NOT mutate the map during a walk; the walk reads
the next entry after the visitor returns, so mutation during a walk is undefined
behaviour.

#### Scenario: Reject NULL arguments

- **WHEN** the map is NULL or the visitor is NULL
- **THEN** the function returns `ERROR_CODE_NULL_POINTER`