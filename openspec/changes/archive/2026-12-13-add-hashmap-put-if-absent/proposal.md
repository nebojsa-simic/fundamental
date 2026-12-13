# Proposal

## Why

Slice 1 of the file/INI consolidation epic (issue #18) must land first because
it unblocks slice 5: the new INI loader stores duplicate keys **first-wins**,
and today the only insert primitive is `fun_hashmap_put()`, which replaces the
existing value (last-wins). Baking that replace into the parser would lose the
first value silently.

The same slice closes a crash path. `fun_hashmap_put/get/contains/remove` read
`map->hash_fn` and call it with no guard, and `fun_hashmap_destroy()` clears
`hash_fn` to NULL. Any of those operations on a destroyed or zero-initialised
map is therefore a call through a NULL function pointer (SIGSEGV /
0xC0000005). `fun_hashmap_size()` and `fun_hashmap_for_each()` do not hash and
are already safe.

## What Changes

- Add `CanReturnError(bool) fun_hashmap_put_if_absent(HashMap *map, const void
  *key, const void *value)`. Present key: `value=false`, stored slot untouched,
  `ERROR_CODE_NO_ERROR`. Absent key: copy in, `value=true`. NULL argument:
  `ERROR_CODE_NULL_POINTER`. Allocation failure: map unchanged,
  `ERROR_CODE_HASHMAP_FULL`. `value` is `false` on every error path.
- Add `ERROR_CODE_HASHMAP_DESTROYED` (205) and return it from
  `fun_hashmap_put`, `fun_hashmap_put_if_absent`, `fun_hashmap_get`,
  `fun_hashmap_contains` and `fun_hashmap_remove` when the map has no bucket
  array or `bucket_count == 0`, checked before `hash_fn` is called.
- Expose `fun_hashmap_<K>_<V>_put_if_absent()` returning `boolResult` from
  `DEFINE_HASHMAP_TYPE`, `DEFINE_HASHMAP_TYPE_CUSTOM` and
  `DEFINE_HASHMAP_STRING_KEY`.
- Zero-initialise the value returned by the typed `_get` wrappers, so a failed
  lookup returns `0`/zeroed bytes instead of an uninitialised local now that
  failure is reported rather than crashed.
- Refactor `fun_hashmap_put` onto shared helpers so replace and first-wins
  insert cannot drift; keep replace semantics unchanged.
- **Behavioural change:** a HashMap operation on a destroyed map used to crash;
  it now returns `ERROR_CODE_HASHMAP_DESTROYED`. No caller can depend on the
  previous behaviour.
- Fix `tests/hashmap/test.c` failure accounting: every failure path increments
  `g_failures`, so a regression actually fails the suite and the repo runners.
  This is test-only work and carries no capability requirement.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `collections`: HashMap gains a first-wins insert primitive, typed macro
  wrappers for it, a defined zero value for failed typed lookups, and an
  explicit error for operations on a destroyed map.

## Impact

- `include/fundamental/hashmap/hashmap.h` — new prototype, new error code,
  `put_if_absent` in three macro families, zero-initialised typed getters.
- `src/hashmap/hashmap.c` — shared insert helper, destroyed-map guard.
- `tests/hashmap/test.c` — new coverage plus corrected failure accounting.
- No new module dependency, no OS-specific code, no arch changes.
- Future consumer: slice 5 of issue #18 (config INI first-wins).
- Known pre-existing defect, not fixed here: `DEFINE_HASHMAP_STRING_KEY` stores
  a `char *` but hands `&key` (a `char **`) to `fun_hash_string` /
  `fun_equals_string`, so that family hashes and compares the pointer variable
  instead of the string. The new wrapper inherits that defect; it is
  compile-checked but not exercised at run time by this change (see design.md,
  Risks). Fix belongs to slice 5.
- Docs: `.opencode/skills/fundamental-collections.md` is not updated here; the
  skill refresh ships with slice 5.
- Follow-up outside this change: `openspec/specs/collections/spec.md` still
  specifies the removed `fun_hmap_string_int_*` API and a `put()` that frees the
  previous value. Left as is; it needs its own change id.