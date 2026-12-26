# Spec Delta: Memory

## ADDED Requirements

### Requirement: Memory Failure Error Codes

Memory operations SHALL report documented `ERROR_CODE_*` failures: an
over-limit allocation or reallocation SHALL report
`ERROR_CODE_MEMORY_ALLOCATION_FAILED`; a rejected null argument SHALL report
`ERROR_CODE_NULL_POINTER`; a platform-detected invalid argument or memory block
SHALL report `ERROR_CODE_INVALID_ARGUMENT`; a platform-detected size overflow
SHALL report `ERROR_CODE_INTEGER_OVERFLOW`; any other platform failure SHALL
report `ERROR_CODE_MEMORY_OPERATION_FAILED`.

#### Scenario: Allocation cannot be satisfied

- **WHEN** `fun_memory_allocate` is called with a size over the allocation
  limit, such as `(size_t)-1`
- **THEN** the result value is NULL
- **AND** `error.code` is `ERROR_CODE_MEMORY_ALLOCATION_FAILED`

#### Scenario: Reallocation cannot be satisfied

- **WHEN** `fun_memory_reallocate` is called for an existing block with a size
  over the allocation limit, such as `(size_t)-1`
- **THEN** the result value is NULL
- **AND** `error.code` is `ERROR_CODE_MEMORY_ALLOCATION_FAILED`
- **AND** the original block remains valid and freeable

#### Scenario: Null arguments report null pointer

- **WHEN** `fun_memory_fill`, `fun_memory_copy` or `fun_memory_size` is called
  with a required NULL pointer
- **THEN** the error code is `ERROR_CODE_NULL_POINTER`
- **AND** `fun_memory_size(NULL)` returns a value of 0

#### Scenario: Invalid platform parameter

- **WHEN** the operating system reports `EINVAL` or `ERROR_INVALID_PARAMETER`
  for a memory operation
- **THEN** the error code is `ERROR_CODE_INVALID_ARGUMENT`

#### Scenario: Windows heap rejects an invalid memory block

- **WHEN** on Windows the heap validator rejects a block passed to
  `fun_memory_fill` or `fun_memory_size`
- **THEN** the error code is `ERROR_CODE_INVALID_ARGUMENT`

#### Scenario: Unclassified operation failure

- **WHEN** a memory operation fails for a reason with no more specific code
- **THEN** the error code is `ERROR_CODE_MEMORY_OPERATION_FAILED`
- **AND** `.message` names the failing operation

#### Scenario: Integer overflow maps to overflow code

- **WHEN** a memory operation fails because a platform size calculation
  overflows (`EOVERFLOW` or `ERROR_ARITHMETIC_OVERFLOW`)
- **THEN** the error code is `ERROR_CODE_INTEGER_OVERFLOW`
