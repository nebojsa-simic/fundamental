# Proposal

## Why

`openspec/specs/collections/spec.md` still describes a HashMap API that does not
exist: `fun_hmap_string_int_create/put/get/size` was replaced by the generic
`fun_hashmap_create/put/get/contains/remove/size` plus the typed macros. One
scenario goes further and specifies behaviour that contradicts the code: it says
a duplicate `put` frees the previous value, while `fun_hashmap_put()` copies the
new value over the stored bytes in place (`src/hashmap/hashmap.c`), and stored
values are inline copies, never caller-owned pointers the map could free.

The drift was already present before the first-wins insert landed (issue #18,
slice 1) and the archive of that slice left both true and false statements in
the same file. Anyone reading the capability, or an agent generating code from
it, is told to call functions that do not exist.

## What Changes

- Rewrite the HashMap parts of the `collections` capability to name the real API:
  `fun_hashmap_create(key_size, value_size, bucket_count, hash_fn, equals_fn)`,
  the generic `fun_hashmap_*` operations, and the typed macro families.
- Correct duplicate-key semantics: a second `put` copies the new value over the
  stored one in place; nothing is freed, the entry count is unchanged, and the
  map never takes ownership of pointer values.
- Correct size-query and collision scenarios to use real function names.
- Documentation (not spec-level): document first-wins insert, the destroyed-map
  error and the typed wrappers in `AGENTS.md` and
  `.opencode/skills/fundamental-collections.md`, which is also vendored into
  `fundamental-cli`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `collections`: the Hash Map Associative Storage, Performance Characteristics,
  Standard Container Operations and Boundary Condition Handling requirements stop
  naming the removed `fun_hmap_string_int_*` API, and duplicate-key handling is
  corrected to match the implementation.

## Impact

- `openspec/specs/collections/spec.md` via the delta in this change.
- `AGENTS.md` (module notes) and `.opencode/skills/fundamental-collections.md`.
- `../fundamental-cli/vendor/fundamental/` after re-vendoring the skill, then a
  commit in that repository.
- No code changes. Out of scope and left for a separate cleanup: the same spec's
  legacy array scenarios name non-existent error codes (`OUT_OF_MEMORY`,
  `EXPECTED_CAPACITY_ZERO`, `INVALID_PARAMETER_NULL_PTR`,
  `COLLECTION_EMPTY_CONDITION`) and removed array functions
  (`fun_array_int_remove_last`).