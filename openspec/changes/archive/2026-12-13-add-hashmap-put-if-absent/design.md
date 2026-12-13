# Design

## Context

See `proposal.md` for motivation and `specs/collections/spec.md` for the
behaviour contract.

Current state that shapes the approach (from `src/hashmap/hashmap.c` and
`include/fundamental/hashmap/hashmap.h`):

- `fun_hashmap_put()` does find-in-chain, replace-value, then — only when the
  key is absent — three allocations (entry, key, value) with a prepend into the
  bucket chain. There is no shared append helper, so a second insert primitive
  would duplicate the allocation and cleanup ladder.
- Every operation starts with `map->hash_fn(key)`. `fun_hashmap_destroy()` sets
  `hash_fn = NULL`, so a destroyed map — and a zero-initialised `HashMap` — dies
  on a NULL call, before `hash % bucket_count` is ever reached.
  `fun_hashmap_for_each()` and `fun_hashmap_size()` do not call `hash_fn` and are
  already safe on such maps.
- `DEFINE_RESULT_TYPE(bool)` defines **`boolResult`**, matching every other
  boolean-returning function in the library.
- Error codes are module-local macros; `ERROR_CODE_HASHMAP_DESTROYED` takes 205,
  the slot after hashmap's own 201–203 and after object-pool's 204. The 2xx
  range is not a registry: `error.h` already has collisions (241 is both
  `ERROR_CODE_KEY_EXISTS` and `ERROR_CODE_NETWORK_SERVER_WRONG_CONFIG_TYPE`),
  and slice 2 owns any real taxonomy.
- `fun_memory_allocate()` has no fault-injection hook. A map created with
  `value_size = SIZE_MAX / 2` fails the value allocation deterministically on
  both platforms, reported by the spike as `ERROR_CODE_HASHMAP_FULL` with
  `entry_count` still 0: Linux refuses at the
  `size > SIZE_MAX - sizeof(MemoryBlockHeader) - PAGE_SIZE` guard in
  `arch/memory/linux-amd64/memory.c` with errno 12, Windows with
  `HeapAlloc` error 8. `key_size` produces the same failure for the key path.
- The typed `_get` wrappers do `V value; fun_hashmap_get(...); (void)result;
  return value;`, so a failed lookup reads an uninitialised local.
- `DEFINE_HASHMAP_STRING_KEY` has a pre-existing defect: it stores a `char *`
  key but passes `&key` (a `char **`) to `fun_hash_string`/`fun_equals_string`,
  which walk the pointer variable's bytes as a string. Left untouched here.

## Goals / Non-Goals

**Goals:**

- One place that owns entry allocation and chaining, so replace-insert and
  first-wins insert cannot diverge.
- A destroyed-map guard that runs before `hash_fn`, shared by every operation
  that hashes a key.
- Typed helpers stay header macros only; no codegen and no new build units.

**Non-Goals:**

- Changing `fun_hashmap_put()` replace semantics (fundamental-cli relies on
  last-wins).
- Adding growth/rehash, iterators, or a value destructor callback.
- Wiring first-wins into the INI parser (slice 5 of issue #18).
- Fixing `fun_error_result()`'s `uint8_t` code parameter (slice 2). The new
  code 205 fits in a byte, so no interaction exists.
- Fixing `DEFINE_HASHMAP_STRING_KEY`'s hash/equals defect, or wiring
  `tests/hashmap/test_custom_types.c` into the build scripts (that file is not
  built today; the custom-family coverage lives in `test.c` to keep one entry
  point per suite).
- Updating `.opencode/skills/fundamental-collections.md`; the skill refresh
  ships with slice 5, which rewrites the file/INI skills anyway.

## Decisions

### Shared insert helper instead of a second implementation

Add to `hashmap.c`:

- `static inline bool hashmap_is_usable(const HashMap *map)` — true when
  `map->buckets != NULL && map->bucket_count != 0`. Called at the top of `put`,
  `put_if_absent`, `get`, `contains` and `remove`, after the NULL-argument
  checks and **before** `map->hash_fn(key)`, because `hash_fn` may be NULL.
- `static ErrorResult hashmap_insert_new(HashMap *map, size_t bucket_idx,
  const void *key, const void *value)` — allocates entry, key and value, copies
  both, prepends to the chain, increments `entry_count`, and unwinds every
  partial allocation on failure, returning `ERROR_CODE_HASHMAP_FULL`.

`hashmap_bucket_index()` stays as it is. `fun_hashmap_put()` becomes: usability
check → hash → index → find → replace-or-`hashmap_insert_new`. 
`fun_hashmap_put_if_absent()` becomes: usability check → hash → index → find →
if found return `{false, NO_ERROR}` (nothing written, nothing allocated);
otherwise run `hashmap_insert_new` and map its error into the result, returning
`{true, NO_ERROR}` on success.

Both functions therefore share the lookup and the insert ladder; the only
difference is the action taken when an entry is found.

Alternative considered: implement `put_if_absent` as "contains, then put" —
rejected: two bucket walks and a redundant allocation window.

### Destroyed-map guard rather than NULL-argument reuse

Code 205 is a module-local macro next to 201–203 in `hashmap.h`, with a message
that says the map is destroyed. Reusing `NULL_POINTER` was rejected because the
pointer itself is fine; only the struct's state is unusable.

Alternative considered: lazily allocate buckets on first use — rejected:
`fun_hashmap_create` owns bucket sizing, and implicit repair would hide a
lifecycle bug instead of reporting it.

### Boolean first-wins result rather than a KEY_EXISTS error

`fun_rbtree_insert` already reports duplicates as `ERROR_CODE_KEY_EXISTS`.
`put_if_absent` does not reuse that style: a duplicate is the normal,
expected outcome for a parser and not an error, so callers would have to
distinguish "expected" from "failure" codes. Issue #18 also fixes the signature
as `CanReturnError(bool)`. `value` is set to `false` on every error return so a
caller that ignores the error code still gets a safe answer.

### Typed wrappers in all three macro families, typed getters zero-initialised

Each family gains:

```c
static inline boolResult fun_hashmap_K_V_put_if_absent(KVHashMap *map, K key,
                                                      V value)
{
    return fun_hashmap_put_if_absent(&map->map, &key, &value);
}
```

(generated identifier is `K##V##HashMap` built from the literal macro arguments,
so `DEFINE_HASHMAP_TYPE(int, int)` yields `intintHashMap` and
`fun_hashmap_int_int_put_if_absent`.) The `String` family uses the same shape
with a `char *` key. It is compile-checked only: that family has a pre-existing
defect (it stores a `char *` but passes `&key`, a `char **`, to
`fun_hash_string`/`fun_equals_string`, so two content-equal but distinct
`char *` keys are treated as different keys). Fixing it belongs to slice 5,
which is the first consumer of string-keyed maps.

Typed `_get` changes `V value;` to `V value = {0};`. Without that, the new
"destroyed map reports an error" path turns a crash into a returned
uninitialised value at every typed call site; with it, a failed lookup is
deterministically zero.

No macro is renamed, so existing call sites are unaffected.

### Test harness: one non-fatal `expect()` that preserves early exit

`tests/hashmap/test.c` prints `FAIL: …` from many branches without incrementing
`g_failures`, so `main()` returns 0 on failure and the repo runner records a
pass. Per `AGENTS.md` and `tests/crypto`, add:

```c
static int expect(int cond, const char *name);   /* 1 on success, 0 on failure */
```

It prints the green check or `FAIL: <name>` and increments `g_failures` on
failure, then returns `cond`. Every existing assertion site becomes
`if (!expect(cond, "name")) { ... }` keeping the current early-return / `goto
cleanup` structure, so a test that fails at `create` never touches an
uninitialised map. `print_test_result()` is removed; `expect()` replaces it.
`main()` already returns `g_failures ? 1 : 0`; with the counters fixed, that exit
code finally reflects a real failure.

### Tests live in `tests/hashmap/test.c`

The suite's build scripts compile `test.c` only. Coverage: raw absent/duplicate
insert, NULL arguments, value- and key-allocation failure, typed helper on
`DEFINE_HASHMAP_TYPE(int, int)`, a `DEFINE_HASHMAP_TYPE_CUSTOM` instantiation,
pointer-valued map duplicate, destroyed and zero-initialised maps for
`put/put_if_absent/get/contains/remove` (with sentinel out-parameters), and
typed getters returning zero.

## Risks / Trade-offs

- **Entry-structure allocation failure is unreachable in tests**: only the key
  and value allocations can be forced with a huge `key_size`/`value_size`, since
  `sizeof(HashMapEntry)` is fixed. That branch stays covered by review, not by
  a test.
- **Destroyed-map guard cost**: one pointer and one size comparison before
  hashing. Negligible against hashing and pointer chasing; no benchmark needed.
- **`DEFINE_HASHMAP_STRING_KEY` is compile-checked only**: that family already
  hashes and compares the key *pointer* variable rather than the string it
  points at, so content-equal distinct `char *` keys are treated as different
  keys. Its runtime contract is slice 5's problem; until then the new wrapper is
  uniform but unproven.
- **Huge-`value_size` test depends on the allocator refusing the size**: Linux
  rejects it at the explicit overflow guard, Windows at `HeapAlloc`. If a future
  allocator accepted `SIZE_MAX / 2`, the subsequent `fun_memory_copy` of that
  many bytes would be a wild read rather than a clean failure, so the test would
  abort loudly instead of silently passing.
- **First-wins is opt-in per call site**: `fun_hashmap_put()` keeps last-wins,
  so a slice-5 caller that forgets to switch still compiles. Mitigated by the
  spec delta naming first-wins as the INI contract and by slice 5's own tests.