# Tasks

## 1. Spec drift

- [x] 1.1 Rewrite `Array Core Operations` against
      `fun_array_create/push/get/set/destroy`: capacity floor of 1 at
      `create(0)`, doubling growth, `ERROR_CODE_REALLOCATION_FAILED` (103),
      `ERROR_CODE_INVALID_INDEX` (101), and the data/count/capacity/element_size
      reset in destroy.
- [x] 1.2 Rewrite the array scenarios in `Boundary Condition Handling`:
      reallocation failure leaves the array intact, `create(0)` allocates one
      element up front, empty access reports `ERROR_CODE_INVALID_INDEX`, NULL
      array reports `ERROR_CODE_NULL_POINTER`.
- [x] 1.3 Rewrite the `Underflow handling in collections` scenario (it specified
      `fun_array_int_remove_last`, which does not exist) to state that the array
      API has no removal operation, and rewrite `Interrupted destruction safety`
      into the observable destroy contract in `Resource Cleanup Completeness`.

## 2. Documentation

- [x] 2.1 `.opencode/skills/fundamental-collections.md`: replace
      `fun_array_int_length` with `fun_array_int_size`, remove the
      `fun_array_int_pop` call, use the generated type names
      (`intArray`/`intArrayResult`, not `IntArray`/`IntArrayResult`), and correct
      "Index bounds not checked" — `get` and `set` return
      `ERROR_CODE_INVALID_INDEX`.

## 3. Verification

- [x] 3.1 `openspec validate fix-collections-array-spec-drift --strict`.
- [x] 3.2 Compile-check the corrected skill snippet with
      `-Wall -Wextra -Werror` on Windows and Linux.
- [x] 3.3 Full suite on Windows and Linux, plus `./check-build-scripts.sh`
      (no code changed, so any failure is pre-existing).
- [x] 3.4 Re-vendor into `../fundamental-cli` and run its Windows smoke test.