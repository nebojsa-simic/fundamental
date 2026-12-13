# Design

## Context

`include/fundamental/array/array.h` and `src/array/array.c` define the shipped
array: a type-agnostic `Array { data, count, capacity, element_size }` with
`fun_array_create/push/get/set/size/capacity/destroy`, module codes
`ERROR_CODE_INVALID_INDEX` (101), `ERROR_CODE_ARRAY_FULL` (102) and
`ERROR_CODE_REALLOCATION_FAILED` (103), a `create(0)` floor of one element, and
doubling growth. `DEFINE_ARRAY_TYPE(T)` wraps those in `fun_array_<T>_*` and has
no removal operation.

The capability's array scenarios were written against a different design: an
allocation code that does not exist, a lazy initial allocation that was never
implemented, a `remove_last` call, and a `PARTIAL_CLEANUP_OCCURRED` status for a
destroy path that cannot be interrupted.

## Goals / Non-Goals

**Goals:**

- Every error code and function named by the array scenarios resolves to
  something in the public headers.
- Each scenario states an outcome a test can observe against the current code.

**Non-Goals:**

- Adding a removal/`pop` operation to the array module (the spec must describe
  the API, not invent one).
- Changing array behaviour to match the old text (lazy zero-capacity
  allocation, `OUT_OF_MEMORY` code).
- Touching the HashMap or tree requirements.

## Decisions

### Describe the API as it is, not as it was planned

Where the old text and the code disagree, the delta follows the code. The one
scenario that cannot be re-expressed as a positive requirement (`Underflow
handling in collections`) is rewritten to state the absence of a removal API:
`openspec validate` refuses a MODIFIED block that drops a scenario, and rewriting
keeps the requirement's identity while removing the false claim.

Alternative considered: drop the scenario entirely — rejected by the CLI, and
indeed there is a real contract to state (no `pop`, `count` only moves through
`push`/`destroy`).

### `Interrupted destruction safety` becomes an observable destroy contract

"Interrupted" has no meaning here: `fun_array_destroy` is a single
check-and-free, not a multi-stage cleanup that a caller can interrupt. The
replacement scenario states what is observable and already true — one free, the
struct reset, and a second destroy succeeding without a double free — which is
also what `tests/collections` exercises.

### Growth and capacity claims get concrete numbers

"min(INITIAL_CAPACITY) constraint" and "50% efficiency" were vague. The delta
states the floor (capacity 1 for `create(0)`) and the doubling rule, so the
scenario is checkable by reading `fun_array_push`.

## Risks / Trade-offs

- **Stale scenario names survive**: `openspec` keeps the scenario headings
  (`Underflow handling in collections`, `Interrupted destruction safety`) even
  though their content now describes different, real contracts. Renaming a
  scenario would look like an addition plus an omission to the validator, so the
  headings stay and the bodies carry the truth.
- **`ERROR_CODE_ARRAY_FULL` (102) stays unused** by the current implementation.
  Not addressed here: unused-but-defined is not drift a reader can be misled by,
  and pruning codes belongs with a taxonomy change.
- **No new tests**: every scenario restated here describes behaviour that exists in
  `src/array/array.c` today, but `tests/collections` only exercises part of it —
  it creates, pushes, reads, grows and destroys, yet it *discards* the result of
  the out-of-bounds `get`, does not assert the reset fields or the second-destroy
  no-op, and does not assert `create(0)` capacity of 1. Tightening those
  assertions is a separate test-only change; this change deliberately ships no
  code. The scenarios therefore describe verified-by-reading behaviour, not
  verified-by-test behaviour.