# Spec Delta: Collections

## MODIFIED Requirements

### Requirement: Hash Map Associative Storage
The collections module SHALL provide OS-agnostic hash map functionality using library's cross-platform memory services for all allocation needs.

#### Scenario: Create hash map
- **WHEN** fun_hashmap_create(key_size, value_size, bucket_count, hash_fn, equals_fn) is called
- **THEN** a HashMap with the requested number of buckets is allocated and zeroed
- **AND** key_size, value_size and the hash/equality callbacks are stored on it
- **IF** allocation of buckets fails
- **THEN** ErrorResult.code indicates the memory failure
- **AND** a NULL hash_fn or equals_fn reports ERROR_CODE_INVALID_HASH
- **AND** all allocation handled through fun_memory_ functions internally

#### Scenario: Insert key-value pairs
- **WHEN** fun_hashmap_put(map, key, value) is called
- **THEN** the key and value bytes are copied into the map
- **IF** key already exists
- **THEN** the stored value is overwritten in place and the entry count is unchanged
- **IF** memory for new entry unavailable
- **THEN** the map is unchanged and ErrorResult.code indicates ERROR_CODE_HASHMAP_FULL
- **AND** internal key/value storage memory managed through library's fun_memory_* functions

#### Scenario: Insert only when the key is absent
- **WHEN** fun_hashmap_put_if_absent(map, key, value) is called
- **THEN** an absent key is inserted, the value is copied in and the boolean result is true
- **AND** a present key keeps its stored value, allocates nothing and reports the boolean result false
- **AND** the boolean result is false whenever the call reports an error

#### Scenario: Retrieve values by key
- **WHEN** fun_hashmap_get(map, key, out_value) is called for stored key
- **THEN** the stored value is copied to out_value with success result
- **IF** key not present in map
- **THEN** ErrorResult.code indicates KEY_NOT_FOUND condition
- **AND** out_value keeps its previous contents
- **AND** no platform-specific code used for value retrieval

### Requirement: Performance Characteristics
Collections module SHALL provide OS-agnostic performance with predictable characteristics consistent across platforms.

#### Scenario: O(1) hash map access average case
- **WHEN** fun_hashmap_get is called with uniformly distributed data
- **THEN** expected access performance is O(1) constant time
- **IF** significant hash collisions occur
- **THEN** fallback mechanisms maintain reasonable performance
- **AND** performance identical across Windows, Linux and other supported platforms

#### Scenario: O(log n) tree operations
- **WHEN** tree operations (insert, find, delete) are performed
- **THEN** self-balancing ensures O(log n) performance guarantee
- **AND** red-black coloring invariant maintained during rotations
- **AND** tree operations remain platform-agnostic using library functions only

### Requirement: Standard Container Operations
Collections module SHALL provide standard container methods across all structures using OS-agnostic operations and memory management from the library.

#### Scenario: Size queries
- **WHEN** fun_array_int_size, fun_hashmap_size, etc. called
- **THEN** current logical element count is returned (not memory capacity)
- **AND** value represents actual populated entries
- **AND** operation has no OS-specific code

#### Scenario: Empty structure handling
- **WHEN** operations performed on empty collections
- **THEN** appropriate boundary behaviors occur (get() fails, size() returns 0)
- **AND** no memory dereference errors occur
- **AND** all implementations rely purely on library functions and types

### Requirement: Boundary Condition Handling
Collections module SHALL handle extreme memory and size conditions gracefully while remaining OS-agnostic.

#### Scenario: Maximum memory stress in arrays
- **WHEN** fun_array_int_push repeatedly called until system memory exhaustion
- **THEN** all existing elements preserved in stable state
- **AND** ErrorResult.code indicates OUT_OF_MEMORY condition
- **AND** partial element additions prevent silent data loss
- **AND** all memory stress handling occurs through library functions

#### Scenario: Zero capacity initial array
- **WHEN** fun_array_int_create(0) called with zero initial capacity
- **THEN** IntArray returned with initial growth-ready state
- **AND** first push operation triggers minimal allocation
- **IF** minimal growth allocation fails
- **THEN** error propagated as EXPECTED_CAPACITY_ZERO condition
- **AND** all allocations performed through fun_memory_allocate

#### Scenario: Empty array access
- **WHEN** fun_array_int_get(array, 0) called on empty array (count=0)
- **THEN** no memory dereference occurs for invalid index
- **AND** ErrorResult.code indicates INDEX_OUT_OF_BOUNDS
- **AND** array data structure state remains unchanged

#### Scenario: Massive collision scenarios
- **WHEN** fun_hashmap_put is called with multiple keys producing the same hash
- **THEN** the collision is handled by chaining the entries in one bucket
- **AND** retrieval performance degrades gracefully to O(n) for that specific bucket
- **AND** every collided key still returns its own stored value
- **AND** all memory management for the chain uses only fun_memory_* functions

#### Scenario: High growth rate handling
- **WHEN** array repeatedly grows from 1 → 2 → 4 → 8 → ... → large sizes
- **THEN** memory utilization maintains 50% efficiency during growing phase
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
- **WHEN** fun_array_int_get called with NULL array pointer
- **THEN** no segmentation fault occurs from null dereference
- **AND** ErrorResult.code indicates INVALID_PARAMETER_NULL_PTR condition
- **AND** function fails gracefully with error rather than crashing
- **AND** error handling remains platform-agnostic

#### Scenario: Underflow handling in collections
- **WHEN** fun_array_int_remove_last called on empty array
- **THEN** count remains at 0 without decrementing past lower bound
- **AND** ErrorResult indicates COLLECTION_EMPTY_CONDITION
- **AND** array internal state remains consistent

#### Scenario: Memory fragmentation mitigation
- **WHEN** long-running collection operations create allocation/deallocation cycles
- **THEN** internal memory management attempts optimization via efficient growth strategies
- **AND** memory efficiency maintained during sustained operation
- **IF** defragmentation needed
- **THEN** handled internally by optimized reallocation pattern
- **AND** all memory manipulations using safe library functions