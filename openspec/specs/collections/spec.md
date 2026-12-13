# Collections Module Specification

## Purpose  
The Collections module provides modern dynamic data structures including arrays, maps, trees, and sets with type-safe operations, memory-efficient growth algorithms, and comprehensive error handling. This module expands fundamental library capabilities beyond basic operations to provide container data structures that scale efficiently with use.

### Core Components
- **Arrays** (Vectors): Homogeneous, dynamic arrays with automatic capacity management
- **Hash Maps**: Associative key-value storage with configurable hash functions  
- **Red-Black Trees**: Self-balancing ordered binary trees with guaranteed O(log n) operations
- **Sets**: Unique-element containers with fast membership operations

## Requirements

### Requirement: Array Core Operations
The collections module SHALL provide dynamic arrays supporting common vector operations using the library's cross-platform memory functions for all allocation needs.

#### Scenario: Create array 
- **WHEN** fun_array_int_create(capacity) is called with positive initial capacity
- **THEN** IntArray is returned with capacity allocated elements
- **AND** array.count equals 0 initially
- **IF** allocation fails
- **THEN** ErrorResult indicates allocation error
- **AND** function internally uses fun_memory_allocate for memory acquisition

#### Scenario: Add elements to array
- **WHEN** fun_array_int_push(array, value) is called on non-full array
- **THEN** value is inserted at end of array
- **AND** array.count increases by one
- **AND** no reallocation occurs until capacity exceeded
- **IF** resize needed
- **THEN** function internally uses fun_memory_reallocate to grow storage

#### Scenario: Handle array auto-reallocation
- **WHEN** fun_array_int_push causes capacity overflow
- **THEN** array doubles its capacity with min(INITIAL_CAPACITY) constraint
- **AND** existing elements preserved in memory-safe copy operation
- **IF** allocation of enlarged array fails
- **THEN** original array unchanged and error returned
- **AND** reallocation uses fun_memory_reallocate internally

#### Scenario: Get and set array elements  
- **WHEN** fun_array_int_get(array, index) is called with valid count 
- **THEN** element at specified index is safely returned
- **IF** index >= array.count
- **THEN** operation returns out-of-bounds error code

#### Scenario: Destroy array safely
- **WHEN** fun_array_int_destroy(array) is called with valid array
- **THEN** all array memory is properly freed using fun_memory_free
- **AND** array structure is reset to default state
- **AND** all internal element memory released through library's memory management

### Requirement: Type Safety Through Macro Patterns
Collections module SHALL provide safe type operations using macro expansion patterns that work across all platforms.

#### Scenario: Generate int-specific array operations
- **WHEN** DEFINE_ARRAY_TYPE(int) is used 
- **THEN** IntArray typedef is created
- **AND** fun_array_int_create, fun_array_int_push, fun_array_int_get functions available
- **AND** compile-time type safety enforced across all platforms
- **AND** platform-agnostic type handling without OS-specific code

### Requirement: Memory Safety and Error Handling
Collections module SHALL remain OS-agnostic and rely on the fundamental library's memory management for all allocation needs.

#### Scenario: Safe memory reallocation
- **WHEN** any collection operation requires growth and memory unavailable  
- **THEN** no partial operations occur on old memory
- **AND** original state preserved during allocation failure
- **AND** ErrorResult.code indicates specific memory allocation failure
- **AND** all memory operations delegated to fun_memory_* functions

#### Scenario: Prevent memory leaks
- **WHEN** fun_array_int_destroy is called on array
- **THEN** all internally-allocated memory is freed via library memory management
- **AND** caller does not free intermediate memory directly
- **IF** memory free operation has issues
- **THEN** ErrorResult propagates memory manager errors
- **AND** no OS-specific memory code present in collection implementations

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

### Requirement: Platform Independence
Collections module SHALL not contain any OS-specific code and operate identically on all supported platforms.

#### Scenario: Platform-agnostic operation
- **WHEN** any collection function is executed on any supported platform
- **THEN** function behavior is identical across all platforms
- **AND** results and memory layouts are consistent
- **IF** OS-specific memory management is required
- **THEN** it is handled through fun_memory_* functions only

#### Scenario: Cross-platform allocation
- **WHEN** collection requires memory allocation or deallocation
- **THEN** functions only use fun_memory_* family of functions
- **AND** no direct syscalls or OS memory functions used in collection code
- **AND** Windows VirtualAlloc, Linux mmap, etc. handled in architecture-specific layer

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

### Requirement: Resource Cleanup Completeness
Collections module SHALL ensure complete release of all allocated memory during destruction using only library functions.

#### Scenario: OS-agnostic cleanup
- **WHEN** collections contain elements requiring cleanup
- **THEN** destructors properly clean up through library-provided mechanisms
- **AND** no memory resource abandoned by final destructor call
- **AND** all memory release operations use fun_memory_free exclusively
- **AND** no platform-specific cleanup code present

#### Scenario: Interrupted destruction safety 
- **WHEN** fun_array_int_destroy interrupted during multi-stage cleanup
- **THEN** partial cleanup state prevents resource double-release via library safeguards
- **AND** remaining resources properly tracked for external recovery
- **OR** ErrorResult indicates PARTIAL_CLEANUP_OCCURRED status
- **AND** all cleanup operations remain within library's memory management system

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

### Requirement: HashMap First-Wins Insert

The HashMap module SHALL provide `fun_hashmap_put_if_absent()` to insert a
key/value pair only when the key is not already stored. A present key SHALL
leave the stored pair and the entry count unchanged. The result's boolean flags
whether the pair was inserted and SHALL be `false` whenever the call reports an
error.

#### Scenario: Insert an absent key

- **WHEN** `fun_hashmap_put_if_absent()` is called with a key the map does not
  contain
- **THEN** the key and value are copied into the map
- **AND** the returned result reports `value == true` and
  `ERROR_CODE_NO_ERROR`
- **AND** the entry count increases by exactly one

#### Scenario: Preserve an existing key

- **WHEN** `fun_hashmap_put_if_absent()` is called with a key the map already
  contains
- **THEN** the stored key and value bytes are unchanged
- **AND** the returned result reports `value == false` and
  `ERROR_CODE_NO_ERROR`
- **AND** the entry count is unchanged

#### Scenario: Reject NULL arguments

- **WHEN** the map, key or value argument is NULL
- **THEN** the function returns `ERROR_CODE_NULL_POINTER`
- **AND** the boolean result is `false`
- **AND** the map is unchanged

#### Scenario: Leave the map unchanged when allocation fails

- **GIVEN** a map whose entry count is `n`, which may be `0`
- **WHEN** allocating the key or value storage fails for a key the map does not
  contain
- **THEN** the function returns `ERROR_CODE_HASHMAP_FULL`
- **AND** the boolean result is `false`
- **AND** the entry count is still `n`
- **AND** the key remains absent according to `fun_hashmap_contains()`

#### Scenario: Error result implies a false boolean

- **WHEN** any `fun_hashmap_put_if_absent()` call reports an error code other
  than `ERROR_CODE_NO_ERROR`
- **THEN** the boolean result is `false`

### Requirement: Typed First-Wins Insert Helpers

The type-safe HashMap macro families SHALL expose a
`fun_hashmap_<K>_<V>_put_if_absent()` helper that forwards a by-value key and
value to `fun_hashmap_put_if_absent()` and returns a `boolResult`, so typed
maps need not reach into the raw `HashMap`.

#### Scenario: Typed helper reports insertion outcome

- **WHEN** a typed helper is called twice with the same key and different
  values
- **THEN** the first call returns `value == true` and the second returns
  `value == false`
- **AND** reading the key back yields the first value

#### Scenario: Helper generated by the by-value macro families

- **WHEN** `DEFINE_HASHMAP_TYPE` or `DEFINE_HASHMAP_TYPE_CUSTOM` is used
- **THEN** the generated type provides the `_put_if_absent` helper
- **AND** the helper compiles without warnings when the suite is built with
  `-Wall -Wextra`

#### Scenario: String-key family generates the helper

- **WHEN** `DEFINE_HASHMAP_STRING_KEY` is used
- **THEN** the generated type provides the `_put_if_absent` helper
- **AND** the expansion compiles under `-Wall -Wextra -Werror`
- **AND** no run-time assertion is required, because that family's pre-existing
  hash/equality behaviour is out of scope for this change

### Requirement: HashMap Operations on a Destroyed Map Fail Closed

HashMap operations SHALL return `ERROR_CODE_HASHMAP_DESTROYED` (205) when the
map has no bucket array or a zero bucket count, determined before any hash
function is called. This SHALL apply to `fun_hashmap_put()`,
`fun_hashmap_put_if_absent()`, `fun_hashmap_get()`, `fun_hashmap_contains()`
and `fun_hashmap_remove()`.

#### Scenario: Reject insert into a destroyed map

- **WHEN** `fun_hashmap_put()` or `fun_hashmap_put_if_absent()` is called on a
  zero-initialised or destroyed map
- **THEN** the function returns `ERROR_CODE_HASHMAP_DESTROYED`
- **AND** no entry count changes and no bucket is written

#### Scenario: Reject lookup and removal on a destroyed map

- **WHEN** `fun_hashmap_get()`, `fun_hashmap_contains()` or
  `fun_hashmap_remove()` is called on a zero-initialised or destroyed map
- **THEN** the function returns `ERROR_CODE_HASHMAP_DESTROYED`
- **AND** a caller-supplied out-value or out-flag keeps its previous contents

#### Scenario: Size and walk remain safe on a destroyed map

- **WHEN** `fun_hashmap_size()` or `fun_hashmap_for_each()` is called on a
  destroyed map
- **THEN** `fun_hashmap_size()` returns `0`
- **AND** `fun_hashmap_for_each()` performs no callback and returns
  `ERROR_CODE_NO_ERROR`

### Requirement: Typed Getters Return Zero on Failed Lookup

Because the typed `fun_hashmap_<K>_<V>_get()` wrappers discard the error code,
they SHALL return a zero-initialised value when the lookup fails, whether the
key is missing or the map is destroyed, instead of an uninitialised local.

#### Scenario: Missing key returns zero

- **WHEN** a typed getter is called with a key the map does not contain
- **THEN** the returned value is zero-initialised

#### Scenario: Destroyed map returns zero

- **WHEN** a typed getter is called on a destroyed map
- **THEN** the returned value is zero-initialised
- **AND** no crash occurs

## Constraints
- Collections contain ZERO OS-specific code and run identically on all supported platforms
- All memory allocation and deallocation performed only through fun_memory_* function family  
- Collections do not directly interface with OS system call interfaces
- Thread safety considerations deferred to async module extensions only
- Type safety priorities remain consistent with compile-time checking through macro systems
- Hash functions maintain uniform behavior across all supported platforms
- All memory growth algorithms maintain cross-platform consistency through library abstraction
- Error codes follow standardized library patterns with consistent naming across modules
