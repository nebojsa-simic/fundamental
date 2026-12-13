# Proposal

## Why

The array half of `openspec/specs/collections/spec.md` describes an API that was
never shipped. It names error codes that exist nowhere in the library
(`OUT_OF_MEMORY`, `EXPECTED_CAPACITY_ZERO`, `INVALID_PARAMETER_NULL_PTR`,
`COLLECTION_EMPTY_CONDITION`, `PARTIAL_CLEANUP_OCCURRED`), a function the module
does not have (`fun_array_int_remove_last`), and a growth rule that does not
match the code. It also promises `INDEX_OUT_OF_BOUNDS`, a real library code that
the array API never returns — `fun_array_get`/`fun_array_set` return
`ERROR_CODE_INVALID_INDEX` (101).

`AGENTS.md` tells agents to treat specs as the behaviour contract, so today a
reader following the capability is told to handle conditions and call functions
that cannot occur or do not exist. The same text misleads the compile-time
example in `.opencode/skills/fundamental-collections.md`, which calls
`fun_array_int_length()` and `fun_array_int_pop()`.

## What Changes

- Rewrite `Array Core Operations` against `fun_array_create/push/get/set/size/
  capacity/destroy` and the `DEFINE_ARRAY_TYPE` wrappers: capacity floor of 1 at
  `create(0)`, doubling growth, `ERROR_CODE_INVALID_INDEX` for out-of-range
  access, and the actual owned-memory reset in `destroy`.
- Rewrite the array scenarios in `Boundary Condition Handling` to describe real
  outcomes: reallocation failure surfaces `ERROR_CODE_REALLOCATION_FAILED` with
  the array untouched, `create(0)` allocates one element immediately, an empty
  access reports `ERROR_CODE_INVALID_INDEX` and leaves the array unchanged, and a
  NULL array reports `ERROR_CODE_NULL_POINTER`.
- Rewrite the `Underflow handling in collections` scenario, which specified the
  non-existent `fun_array_int_remove_last`: the array module has no removal
  operation, so the scenario states that shrinking requires building a new array.
- Rewrite the untestable `Interrupted destruction safety` scenario into the
  observable destroy contract: freed once, fields reset, second destroy a no-op,
  and no partial-cleanup status reported.
- Correct the type names in the `Type Safety Through Macro Patterns` scenario:
  `DEFINE_ARRAY_TYPE(int)` generates `intArray`/`intArrayResult` (the macro pastes
  its argument verbatim), not `IntArray`, and the generated function list now
  includes set, size and destroy.
- Correct the array example in `.opencode/skills/fundamental-collections.md`
  (`intArray`/`intArrayResult` type names, `_size` instead of `_length`, no
  `pop`, and bounds *are* checked).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `collections`: the Array Core Operations, Boundary Condition Handling and
  Resource Cleanup Completeness requirements stop naming removed functions and
  invented error codes and instead describe the array API that exists.

## Impact

- `openspec/specs/collections/spec.md` via the delta in this change.
- `.opencode/skills/fundamental-collections.md` (array example), which is also
  vendored into `fundamental-cli`, followed by a commit in that repository.
- No code changes. The HashMap requirements in the same capability are already
  correct after `fix-collections-spec-drift` and are not touched here.