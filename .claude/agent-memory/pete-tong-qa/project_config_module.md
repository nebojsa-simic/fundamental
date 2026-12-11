---
name: Config module QA status
description: QA findings for the config module — test commands, current pass count, INI fixture strategy, pre-existing warnings inventory
type: project
---

Config module was implemented and verified clean on 2026-03-14. README.md documentation updated 2026-03-14 (task 21.8).

**2026-04-29 UPDATE:** Fixed Windows mock environment support. Config tests now pass on Windows (were failing to build due to missing `fun_arch_set_envp`).

**2026-12-12 UPDATE (issue #8):** Added INI key enumeration
(`fun_config_for_each_ini()`) and generic map traversal
(`fun_hashmap_for_each()`). Config tests pass **49/49** on Windows and Linux.
The suite now exercises the real INI load path: `test_config.c` writes
`cfgenumfixture.ini` next to the test binary with `fopen`, calls
`fun_config_load("cfgenumfixture", ...)`, and removes the file afterwards. The
unique app name keeps the fixture from affecting the other config tests.

**Test command:** `pwsh -Command "& C:\Users\nsimi\workspaces-win\fundamental\tests\config\build-windows-amd64.bat"` then `pwsh -Command "& C:\Users\nsimi\workspaces-win\fundamental\tests\config\test.exe"`
**Full suite:** `pwsh -Command "& C:\Users\nsimi\workspaces-win\fundamental\run-tests-windows-amd64.bat"`
**Result:** 49/49 config tests pass. Hashmap suite (including
`fun_hashmap_for_each`) also passes. `openspec validate --specs` may report
pre-existing "requirement text is very long" warnings across older specs.

**Pre-existing warnings (not caused by config module):**
- hashmap.c: `fun_memory_copy` discards `const` qualifier (3 occurrences) — pre-existing
- rbtree.h: `ERROR_CODE_KEY_NOT_FOUND 302` and `ERROR_CODE_KEY_EXISTS 301` overflow `uint8_t` — pre-existing bug in rbtree (302 truncates to 46, 301 to 45). Tests still pass because tests check values that work with the truncated codes, but this is a real bug in the rbtree module, not in config.
- stringOperations.c: unused variable `original_begin` — pre-existing
- filesystem/directory.c: unused functions `add_entry_to_buffer`, `find_last_separator` — pre-existing
- file_exists.c: unused `fun_wide_string_length` — pre-existing

**Why:** Config module is Complete. The earlier workaround (exercising INI
storage through CLI args) was replaced by a real fixture file now that
enumeration needs the actual INI source.
**How to apply:** When retesting config or rbtree, expect the warnings above. The
rbtree `uint8_t` overflow is a latent bug to watch if rbtree error codes are
ever checked by value. If the config fixture file is left behind after a crash,
delete `tests/config/cfgenumfixture.ini` before re-running.