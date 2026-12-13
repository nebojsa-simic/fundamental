# Design

## Context

`openspec/specs/collections/spec.md` predates the generic HashMap API. Its
HashMap scenarios name `fun_hmap_string_int_create/put/get/size`, and the
duplicate-key scenario claims the previous value is freed. The implementation
(`include/fundamental/hashmap/hashmap.h`, `src/hashmap/hashmap.c`) provides
`fun_hashmap_create` over caller-supplied `key_size`/`value_size` and
copy-in/copy-out operations; values are inline bytes, so a replace copies in
place and frees nothing. `fun_hashmap_put_if_absent` was added by the
`add-hashmap-put-if-absent` change and is already specified there.

## Goals / Non-Goals

**Goals:**

- Every function named in the capability exists in the public header.
- Duplicate-key behaviour matches the code, and first-wins is described once
  (in the first-wins requirement) with a pointer from the duplicate-key
  scenario.

**Non-Goals:**

- Renaming or re-splitting the capability.
- Fixing the unrelated array scenario text (non-existent error codes such as
  `OUT_OF_MEMORY`, `EXPECTED_CAPACITY_ZERO`, `INVALID_PARAMETER_NULL_PTR`,
  `COLLECTION_EMPTY_CONDITION`, and the removed `fun_array_int_remove_last`);
  those need their own survey of the array API.
- Changing any code.

## Decisions

### Correct the four affected requirements in place with MODIFIED deltas

The changed text sits inside existing requirement blocks, so `MODIFIED` with the
full block (including unchanged scenarios) is the only operation that keeps
archive-time merge lossless. Scenarios outside the HashMap surface are copied
verbatim.

Alternative considered: `REMOVED` plus `ADDED` for the HashMap requirements —
rejected: it would drop the requirement's identity and rewrite history rather
than correct it.

### First-wins gets its own scenario instead of being folded into "Insert key-value pairs"

`fun_hashmap_put` and `fun_hashmap_put_if_absent` now have opposite duplicate
semantics. Keeping one scenario per function keeps each criterion testable and
matches the dedicated requirement added by `add-hashmap-put-if-absent`.

### Documentation lives outside the capability

`AGENTS.md` and `.opencode/skills/fundamental-collections.md` describe usage, not
behaviour contracts, so they are edited directly and covered by tasks rather than
by spec deltas.

## Risks / Trade-offs

- **Spec asserts behaviour the tests do not cover directly**: "every collided key
  returns its own value" and "a missing key leaves out_value untouched" are
  covered by `tests/hashmap` (collision test, sentinel out-parameter tests) after
  the first-wins change, so no new test is needed here.
- **Verbatim copying of unchanged scenarios** keeps pre-existing inaccuracies in
  the array scenarios alive. Deliberate: they are already out of scope and are
  recorded in the proposal so they are not mistaken for newly introduced drift.