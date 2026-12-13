# Tasks

## 1. Header and error code

- [x] 1.1 Add `ERROR_CODE_HASHMAP_DESTROYED` (205) in
      `include/fundamental/hashmap/hashmap.h` next to the existing hashmap
      codes (201–203); 204 is already `ERROR_CODE_POOL_LEAKED`.
- [x] 1.2 Declare `CanReturnError(bool) fun_hashmap_put_if_absent(HashMap *map,
      const void *key, const void *value)` with a short contract comment
      (present => `false`, absent => `true`, NULL => `NULL_POINTER`,
      allocation failure => `HASHMAP_FULL`, destroyed => `HASHMAP_DESTROYED`,
      `false` on every error).
- [x] 1.3 Add `fun_hashmap_<K>_<V>_put_if_absent()` returning `boolResult` to
      `DEFINE_HASHMAP_TYPE`, `DEFINE_HASHMAP_TYPE_CUSTOM` and
      `DEFINE_HASHMAP_STRING_KEY` (note the spelling: `DEFINE_RESULT_TYPE(bool)`
      defines `boolResult`).
- [x] 1.4 Zero-initialise the returned value in the typed `_get` wrappers of all
      three macro families (`V value = {0};`).

## 2. Implementation

- [x] 2.1 Add `hashmap_is_usable()` (`buckets != NULL && bucket_count != 0`) and
      return `ERROR_CODE_HASHMAP_DESTROYED` from `put`, `put_if_absent`, `get`,
      `contains` and `remove` — checked after the NULL-argument checks and
      before `map->hash_fn(key)` is called. Do not write out-parameters in the
      rejected case.
- [x] 2.2 Add `hashmap_insert_new()` (entry + key + value allocation, prepend,
      `entry_count++`, full unwind on failure) and rewrite `fun_hashmap_put()`
      on top of it with unchanged replace semantics.
- [x] 2.3 Implement `fun_hashmap_put_if_absent()`: found => `{false,
      NO_ERROR}`, no write, no allocation; absent => `hashmap_insert_new`, then
      `{true, NO_ERROR}` or `{false, HASHMAP_FULL}`.

## 3. Tests

- [x] 3.1 Rewrite `tests/hashmap/test.c` reporting on
      `static int expect(int cond, const char *name)` that increments
      `g_failures` and returns `cond`; convert every assertion site to
      `if (!expect(...))` while keeping the existing early-return/`goto cleanup`
      structure. Remove `print_test_result` in favour of `expect`, and let
      `main()` return non-zero when `g_failures` is set.
- [x] 3.2 Cover `fun_hashmap_put_if_absent` on the raw API: absent insert
      (value true, count 1, readable value), duplicate insert (value false,
      stored bytes and `entry_count` unchanged), NULL map/key/value =>
      `NULL_POINTER` with `value == false`.
- [x] 3.3 Cover value-allocation failure: `fun_hashmap_create(sizeof(int),
      SIZE_MAX / 2, 16, fun_hash_int, fun_equals_int)`, then `put_if_absent`
      for an absent key => `HASHMAP_FULL`, `value == false`,
      `entry_count == 0`, `contains` still false, `destroy` succeeds.
- [x] 3.4 Cover key-allocation failure the same way with
      `key_size = SIZE_MAX / 2` and a valid `value_size`.
- [x] 3.5 Cover the typed helper on `DEFINE_HASHMAP_TYPE(int, int)`: first call
      true, second call false, first value preserved.
- [x] 3.6 Cover a `DEFINE_HASHMAP_TYPE_CUSTOM` instantiation (local struct with
      explicit hash/equals functions defined before the macro) through the same
      first-wins assertions, so the second macro family is compiled and run.
- [x] 3.7 Cover a pointer-valued map through the raw API (`key_size`
      `sizeof(int)`, `value_size` `sizeof(void *)`, `fun_hash_int`/
      `fun_equals_int`): `put_if_absent` on a duplicate key keeps the
      originally stored pointer. The macro families cannot express a `void *`
      value type because the generated names paste the literal arguments.
- [x] 3.8 Cover destroyed and zero-initialised maps: `put`/`put_if_absent`/
      `get`/`contains`/`remove` all return `ERROR_CODE_HASHMAP_DESTROYED` and
      `put_if_absent` also reports `value == false`; `get` leaves a seeded
      out-value and `contains` a seeded out-flag untouched; `size` returns 0;
      `for_each` visits nothing and succeeds.
- [x] 3.9 Cover typed getters returning zero for a missing key and for a
      destroyed map.
- [x] 3.10 Instantiate `DEFINE_HASHMAP_STRING_KEY(int)` in `test.c` as a
      compile-only check: the typedefs and inline bodies are parsed and emitted
      as unused `static inline`, so it costs nothing at run time and the check
      stays re-runnable. Assert nothing at run time, because that family's
      hash/equals defect is slice 5's.

## 4. Verification

- [x] 4.1 Build and run `tests/hashmap` on Windows
      (`build-windows-amd64.bat` + `test.exe`, which already uses
      `-Wall -Wextra`).
- [x] 4.2 Build and run `tests/hashmap` on Linux (WSL:
      `build-linux-amd64.sh` + `./test`) and rebuild once with
      `-Wall -Wextra -Werror` to prove the new macros are warning-free.
- [x] 4.3 Prove the harness now fails: invert one assertion locally, confirm
      `test.exe`/`test` exits non-zero, then revert the inversion.
- [x] 4.4 Run the full suite on both platforms
      (`run-tests-windows-amd64.bat`, `./run-tests-linux-amd64.sh`) and confirm
      no regression.
- [x] 4.5 Run `clang-format -i -style=file` over the touched files and
      `check-build-scripts.sh`.
- [x] 4.6 Run `openspec validate add-hashmap-put-if-absent --strict`.