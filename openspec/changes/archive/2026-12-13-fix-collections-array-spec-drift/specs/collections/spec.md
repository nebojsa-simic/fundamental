# Spec Delta: Collections

## MODIFIED Requirements

### Requirement: Array Core Operations
The collections module SHALL provide dynamic arrays supporting common vector operations using the library's cross-platform memory functions for all allocation needs.

#### Scenario: Create array
- **WHEN** fun_array_int_create(capacity) is called with positive initial capacity
- **THEN** an intArray is returned whose backing array has `capacity` allocated elements
- **AND** its count is 0
- **IF** allocation fails
- **THEN** the returned error is the allocation failure and the value is unusable
- **AND** function internally uses fun_memory_allocate for memory acquisition

#### Scenario: Create array with zero capacity
- **WHEN** fun_array_int_create(0) is called
- **THEN** capacity is floored at 1 and one element is allocated immediately
- **AND** count is 0
- **AND** no further allocation happens until a push would exceed capacity

#### Scenario: Add elements to array
- **WHEN** fun_array_int_push(array, value) is called on non-full array
- **THEN** the value bytes are copied after the last element
- **AND** array count increases by one
- **AND** no reallocation occurs until capacity exceeded
- **IF** resize needed
- **THEN** function internally uses fun_memory_reallocate to grow storage

#### Scenario: Handle array auto-reallocation
- **WHEN** fun_array_int_push is called while count equals capacity
- **THEN** the data block is reallocated to twice the capacity
- **AND** existing elements are preserved byte for byte
- **IF** the reallocation fails
- **THEN** data, count and capacity are unchanged and the call returns ERROR_CODE_REALLOCATION_FAILED (103)
- **AND** reallocation uses fun_memory_reallocate internally

#### Scenario: Get and set array elements
- **WHEN** fun_array_int_get or fun_array_int_set is called with a valid index
- **THEN** the element bytes are copied to or from the caller's slot
- **IF** index >= array.count
- **THEN** the call returns ERROR_CODE_INVALID_INDEX (101) and writes nothing

#### Scenario: Destroy array safely
- **WHEN** fun_array_int_destroy(array) is called on a live array
- **THEN** the backing block is freed exactly once using fun_memory_free
- **AND** data, count, capacity and element_size are reset to NULL and zero
- **AND** a second destroy on the same array returns ERROR_CODE_NO_ERROR

### Requirement: Type Safety Through Macro Patterns
Collections module SHALL provide safe type operations using macro expansion patterns that work across all platforms.

#### Scenario: Generate int-specific array operations
- **WHEN** DEFINE_ARRAY_TYPE(int) is used
- **THEN** the intArray typedef and intArrayResult result type are created
- **AND** fun_array_int_create, fun_array_int_push, fun_array_int_get, fun_array_int_set, fun_array_int_size and fun_array_int_destroy are available
- **AND** compile-time type safety enforced across all platforms
- **AND** platform-agnostic type handling without OS-specific code

### Requirement: Boundary Condition Handling
Collections module SHALL handle extreme memory and size conditions gracefully while remaining OS-agnostic.

#### Scenario: Maximum memory stress in arrays
- **WHEN** fun_array_int_push repeatedly called until system memory exhaustion
- **THEN** the array keeps its previous data, count and capacity
- **AND** ErrorResult.code is ERROR_CODE_REALLOCATION_FAILED (103) for the failing push
- **AND** every element accepted before the failure is still readable
- **AND** all memory stress handling occurs through library functions

#### Scenario: Zero capacity initial array
- **WHEN** fun_array_int_create(0) called with zero initial capacity
- **THEN** capacity is 1 and one element is allocated up front
- **AND** count starts at 0 so the array is immediately usable
- **IF** that allocation fails
- **THEN** the allocation error is returned and no partial array is produced
- **AND** all allocations performed through fun_memory_allocate

#### Scenario: Empty array access
- **WHEN** fun_array_int_get(array, 0) called on empty array (count=0)
- **THEN** no memory dereference occurs for invalid index
- **AND** ErrorResult.code is ERROR_CODE_INVALID_INDEX (101)
- **AND** the caller's output slot and the array state remain unchanged

#### Scenario: Massive collision scenarios
- **WHEN** fun_hashmap_put is called with multiple keys producing the same hash
- **THEN** the collision is handled by chaining the entries in one bucket
- **AND** retrieval performance degrades gracefully to O(n) for that specific bucket
- **AND** every collided key still returns its own stored value
- **AND** all memory management for the chain uses only fun_memory_* functions

#### Scenario: High growth rate handling
- **WHEN** array repeatedly grows from 1 → 2 → 4 → 8 → ... → large sizes
- **THEN** capacity doubles on each growth step, keeping memory utilization at 50% or better
- **AND** no intermediate memory allocations leaked during resize
- **IF** system memory cannot accommodate requested growth
- **THEN** previous array state preserved and error returned without corruption
- **AND** all resizing operations via fun_memory_reallocate

#### Scenario: Duplicate key handling in maps
- **WHEN** fun_hashmap_put is called with an existing key
- **THEN** the new value bytes are copied over the stored value in place
- **AND** no allocation or deallocation occurs and the map count stays unchanged
- **AND** fun_hashmap_put_if_absent with the same key keeps the first value instead
- **AND** the map never takes ownership of pointer values, so nothing is freed

#### Scenario: Invalid parameter guard
- **WHEN** fun_array_int_get is called with a NULL array pointer or a NULL output slot
- **THEN** no segmentation fault occurs from null dereference
- **AND** ErrorResult.code is ERROR_CODE_NULL_POINTER (1)
- **AND** function fails gracefully with error rather than crashing
- **AND** error handling remains platform-agnostic

#### Scenario: Underflow handling in collections
- **WHEN** a caller needs to shrink an array through the public API
- **THEN** there is no removal or pop operation: the generated API is create, push, get, set, size and destroy
- **AND** callers build a new array and copy the elements they want to keep
- **AND** no underflow state exists, because count changes only through push and destroy

#### Scenario: Memory fragmentation mitigation
- **WHEN** long-running collection operations create allocation/deallocation cycles
- **THEN** internal memory management attempts optimization via efficient growth strategies
- **AND** memory efficiency maintained during sustained operation
- **IF** defragmentation needed
- **THEN** handled internally by optimized reallocation pattern
- **AND** all memory manipulations using safe library functions

### Requirement: Resource Cleanup Completeness
Collections module SHALL ensure complete release of all allocated memory during destruction using only library functions.

#### Scenario: OS-agnostic cleanup
- **WHEN** collections contain elements requiring cleanup
- **THEN** destructors properly clean up through library-provided mechanisms
- **AND** no memory resource abandoned by final destructor call
- **AND** all memory release operations use fun_memory_free exclusively
- **AND** no platform-specific cleanup code present

#### Scenario: Interrupted destruction safety
- **WHEN** fun_array_int_destroy is called on a live array
- **THEN** it performs a single check-and-free with no intermediate state a caller can observe
- **AND** the backing block is freed exactly once through fun_memory_free
- **AND** data becomes NULL and count, capacity and element_size become 0
- **AND** a repeated destroy on the same array returns ERROR_CODE_NO_ERROR without freeing again
- **AND** no partial-cleanup status is reported, because no partial state is reachable
- **AND** all cleanup operations remain within library's memory management system