# Tasks

## 1. Spec drift

- [x] 1.1 Rewrite the `Hash Map Associative Storage` requirement to name
      `fun_hashmap_create/put/get`, add a first-wins scenario, and document the
      in-place replace plus `ERROR_CODE_HASHMAP_FULL` failure path.
- [x] 1.2 Replace `fun_hmap_string_int_get`/`_size` in the
      `Performance Characteristics` and `Standard Container Operations`
      scenarios with the generic names.
- [x] 1.3 Correct the `Massive collision scenarios` and
      `Duplicate key handling in maps` scenarios: chained entries, in-place
      copy, no deallocation, count unchanged, first-wins pointer.

## 2. Documentation

- [x] 2.1 `AGENTS.md`: add a `HashMap first-wins insert` module note covering
      `fun_hashmap_put_if_absent`, the typed `_put_if_absent` wrapper,
      `ERROR_CODE_HASHMAP_DESTROYED`, and the zero-returning typed getter.
- [x] 2.2 `.opencode/skills/fundamental-collections.md`: add `put_if_absent` to
      the HashMap quick-reference row and a copy-paste first-wins example with
      the destroyed-map note.

## 3. Verification

- [x] 3.1 `openspec validate fix-collections-spec-drift --strict`.
- [x] 3.2 `./check-build-scripts.sh` and the repo test suites are unaffected
      (no code changed); run the full suite on Windows and Linux to confirm.
- [x] 3.3 Re-vendor `.opencode/skills` into `../fundamental-cli` and run its
      Windows smoke test.