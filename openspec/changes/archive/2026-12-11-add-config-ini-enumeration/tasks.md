# Tasks

## 1. HashMap traversal primitive

- [x] 1.1 Declare `HashMapEachFunction` and `fun_hashmap_for_each()` in
  `include/fundamental/hashmap/hashmap.h`, documenting that the callback
  receives the map's stored key/value slots, that `false` stops the walk, and
  that the map must not be mutated during the walk.
- [x] 1.2 Implement `fun_hashmap_for_each()` in `src/hashmap/hashmap.c`:
  reject NULL map/callback, walk buckets and chains, return success on both
  full and early-stopped walks.
- [x] 1.3 Add a hashmap test covering full traversal, early stop, NULL
  context forwarding, and NULL arguments.

## 2. Config INI enumeration

- [x] 2.1 Declare `FunConfigIniEachFn` and `fun_config_for_each_ini()` in
  `include/fundamental/config/config.h`, documenting: INI only (no CLI/env),
  unspecified order, early stop returns success, the visited count includes the
  stopping pair, and key/value lifetime until `fun_config_destroy()`.
- [x] 2.2 Implement `fun_config_for_each_ini()` in `src/config/config.c` over
  `ini_map` via `fun_hashmap_for_each()`, returning the visited count and
  `ERROR_CODE_NULL_POINTER` for a NULL config or visitor.
- [x] 2.3 Document the enumeration pattern in
  `.opencode/skills/fundamental-config.md`.
- [x] 2.4 Replace the non-existent hashmap-iteration API documented in
  `.opencode/skills/fundamental-collections.md` with `fun_hashmap_for_each()`.

## 3. Tests

- [x] 3.1 Add a `cfgenumfixture.ini` fixture (comments, blank lines, quoted
  value, `key=value` without spaces, duplicate key, empty key, malformed line)
  written next to the test binary, and assert the enumerated pairs match, the
  duplicate appears once with its last value, ignored lines are absent, and the
  returned count equals the number of pairs visited.
- [x] 3.2 Assert CLI (`--config:...`) and environment
  (`CFGENUMFIXTURE_ENV_ONLY`) values are not visited. Read the env-backed key
  once via `fun_config_get_string()` before enumerating so the lazy env cache is
  populated and the exclusion is observable.
- [x] 3.3 Assert early stop returns success and reports the partial count, and
  that a NULL context is forwarded as NULL to every visitor call.
- [x] 3.4 Assert NULL config and NULL visitor return
  `ERROR_CODE_NULL_POINTER`.
- [x] 3.5 Assert a config with no INI file visits nothing and succeeds.
- [x] 3.6 Assert an INI file with no valid pairs (comments/blank lines only)
  visits nothing and succeeds.
- [x] 3.7 Assert an INI key overridden by `--config:` is still visited with its
  INI value while normal lookup returns the CLI value.
- [x] 3.8 Clean up the fixture after the group.

## 4. Verification

- [x] 4.1 Build and run `tests/config` and `tests/hashmap` on Windows: all
  tests pass, no fixture remains.
- [x] 4.2 Build and run the same suites on Linux (WSL): all tests pass, no
  fixture remains.
- [x] 4.3 Validate the change with `openspec validate add-config-ini-enumeration`.
- [x] 4.4 Vendor the library into `fundamental-cli` and run its smoke tests
  (pre-push checklist).