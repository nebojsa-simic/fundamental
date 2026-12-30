# Tasks

## 1. Remove startup memory intrinsics

- [x] 1.1 Remove the `memcpy`, `memset`, `memmove` and `memcmp` definitions
  (and their stale comments) from `arch/startup/linux-amd64/linux.c`, and
  remove the now-unused `#include "fundamental/memory/memory.h"` (keep
  `fundamental/arch/tls.h` and `<stdint.h>` for the TLS block), leaving the
  entry, argv/env and TLS startup code intact. Verify by compiling the unit
  with `gcc -Os -ffreestanding -I include -c arch/startup/linux-amd64/linux.c
  -o <temp>/linux.o` and confirming `nm --defined-only <temp>/linux.o` defines
  none of `memcpy`, `memset`, `memmove` or `memcmp`, and grep shows the include
  and four definitions are gone. Also verify the negative link contract with a
  temp `<temp>/mem_probe.c` outside `tests/` that defines `cli_main` and
  references `memcpy` through an asm-label wrapper with a volatile size:
  `gcc -Os -ffreestanding -nostdlib -I include <temp>/mem_probe.c
  arch/startup/linux-amd64/linux.c arch/config/linux-amd64/env.c -o
  <temp>/mem_probe` SHALL exit non-zero with an undefined reference to
  `memcpy` (no libgcc/libc fallback linked).
- [x] 1.2 Remove the same four definitions and stale comments from
  `arch/startup/windows-amd64/windows.c`, and remove the now-unused
  `#include <stdint.h>` (only the removed `memmove` used `uintptr_t`; keep
  `<stddef.h>` for `size_t`/`NULL`), leaving entry, argv/env and stack-probe
  code intact. Verify by compiling the unit with MinGW
  `gcc -Os -ffreestanding -I include -c arch/startup/windows-amd64/windows.c
  -o <temp>/windows.o` and confirming `nm --defined-only <temp>/windows.o`
  defines none of the four names and grep shows the removed include and
  definitions are gone. Also verify the negative link contract with a temp
  `<temp>/mem_probe.c` outside `tests/` that defines `cli_main` and references
  `memcpy` through an asm-label wrapper with a volatile size: MinGW `gcc -Os
  -ffreestanding -nostdlib -Wl,--subsystem,console -I include
  <temp>/mem_probe.c arch/startup/windows-amd64/windows.c -lkernel32 -o
  <temp>/mem_probe.exe` SHALL exit non-zero with an undefined reference to
  `memcpy` (no libgcc/libc fallback linked).
- [x] 1.3 From `tests/freestanding/test.c`, remove the `test_startup_memcpy`/
  `test_startup_memset`/`test_startup_memmove`/`test_startup_memcmp` asm-label
  declarations, the `run_startup_memory_tests` function and its call, the stale
  wrapper comment and any include left unused by the removal; keep the clock,
  main-thread TLS, worker TLS isolation and thread-pool checks. Verify by
  building and running `tests/freestanding` with its existing Linux and Windows
  scripts (both exit 0 and both links succeed without undefined `memcpy`/
  `memset`/`memmove`/`memcmp` references, since the startup units no longer
  define them), confirming `./check-test-stdlib.sh` reports no finding for
  `tests/freestanding/test.c`, and grepping the file for `test_startup_` and
  `run_startup_memory` returns nothing.

## 2. Compile all real test build scripts with -Os and anti-synthesis flags

- [x] 2.1 Replace `-O0` with `-Os` in every compiler invocation of the ten
  Linux scripts that use it: `tests/config/build-linux-amd64.sh`,
  `tests/file_exists/build-linux-amd64.sh`,
  `tests/filesystem/build-linux-amd64.sh`, `tests/http/build-linux-amd64.sh`,
  `tests/json/build-linux-amd64.sh`, `tests/network/build-linux-amd64.sh`,
  `tests/platform/build-linux-amd64.sh`, `tests/startup/build-linux-amd64.sh`,
  `tests/stringSubstring/build-linux-amd64.sh` and
  `tests/tsv/build-linux-amd64.sh`. Verify each script contains no `-O0`, every
  compiler invocation contains `-Os`, and each affected suite builds and its
  `test` binary exits 0 when run from its suite directory on Linux.
- [x] 2.2 Replace `-O0` with `-Os` in every compiler invocation of the eleven
  Windows scripts that use it: `tests/config/build-windows-amd64.bat`,
  `tests/file_exists/build-windows-amd64.bat`,
  `tests/filesystem/build-windows-amd64.bat`,
  `tests/http/build-windows-amd64.bat`,
  `tests/json/build-windows-amd64.bat`,
  `tests/network/build-windows-amd64.bat`,
  `tests/path_type/build-windows-amd64.bat`,
  `tests/platform/build-windows-amd64.bat`,
  `tests/startup/build-windows-amd64.bat`,
  `tests/stringSubstring/build-windows-amd64.bat` and
  `tests/tsv/build-windows-amd64.bat`. Verify each script contains no `-O0`,
  every compiler invocation contains `-Os`, and each affected suite builds and
  its `test.exe`/`test.bat` entry exits 0 when run from its suite directory on
  Windows (using `test.bat` for `path_type`).
- [x] 2.3 Add `-Os` to every compiler invocation of the six real scripts that
  have no optimization flag: Windows
  `tests/collections/build-windows-amd64.bat`,
  `tests/fileLock/build-windows-amd64.bat`,
  `tests/hashmap/build-windows-amd64.bat`,
  `tests/rbtree/build-windows-amd64.bat`,
  `tests/set/build-windows-amd64.bat`, and Linux
  `tests/path_type/build-linux-amd64.sh`. Verify each updated invocation
  contains `-Os`, each of the five Windows suites builds and its entry exits 0
  on Windows, and Linux `path_type` builds and its generated `test` entry exits
  0 on Linux.
- [x] 2.4 Inventory all `tests/*/build-*-amd64*.sh`/`.bat` scripts and confirm
  every real script with a compiler invocation carries exactly `-Os` on every
  invocation (no `-O0`, `-O2`, `-Og`, etc.), while the five Windows placeholders
  (`file_concurrent`, `file_durability`, `file_notification`, `file_overflow`,
  `file_page_size` `build-windows-amd64.bat`) remain unchanged with no
  compiler invocation and no optimization flag. If any affected suite build at
  `-Os` fails with an undefined `memcpy`/`memset`/`memmove`/`memcmp` reference,
  rewrite that test source to use the matching `fun_memory_*` primitive
  instead (never add startup intrinsics), record the changed file, and verify
  the suite builds and passes. Verify the inventory result and
  `./check-test-stdlib.sh` are clean.
- [x] 2.5 Add `-fno-builtin` and `-fno-tree-loop-distribute-patterns` to every
  compiler invocation (main, helper and any `-c` invocation) of Linux batch A
  (27 real scripts): `tests/async/build-linux-amd64.sh`,
  `tests/bignumber/build-linux-amd64.sh`,
  `tests/collections/build-linux-amd64.sh`,
  `tests/compute/build-linux-amd64.sh`, `tests/config/build-linux-amd64.sh`,
  `tests/console/build-linux-amd64.sh`, `tests/crypto/build-linux-amd64.sh`,
  `tests/dns/build-linux-amd64.sh`, `tests/error/build-linux-amd64.sh`,
  `tests/file_concurrent/build-linux-amd64.sh`,
  `tests/file_durability/build-linux-amd64.sh`,
  `tests/file_exists/build-linux-amd64.sh`,
  `tests/file_large/build-linux-amd64.sh`,
  `tests/file_notification/build-linux-amd64.sh`,
  `tests/file_overflow/build-linux-amd64.sh`,
  `tests/file_page_size/build-linux-amd64.sh`,
  `tests/file_permission/build-linux-amd64.sh`,
  `tests/fileAppend/build-linux-amd64.sh`,
  `tests/fileHandle/build-linux-amd64.sh`,
  `tests/fileLock/build-linux-amd64.sh`,
  `tests/fileRead/build-linux-amd64.sh`,
  `tests/filesystem/build-linux-amd64.sh`,
  `tests/fileWrite/build-linux-amd64.sh`,
  `tests/freestanding/build-linux-amd64.sh`,
  `tests/gguf/build-linux-amd64.sh`, `tests/hashmap/build-linux-amd64.sh` and
  `tests/http/build-linux-amd64.sh`. Verify each listed script has both flags
  on every compiler invocation alongside `-ffreestanding` and `-Os`, and each
  listed suite builds with its Linux script and its `test` entry exits 0 from
  its suite directory.
- [x] 2.6 Add both flags to every compiler invocation (main, helper and `-c`
  invocation) of Linux batch B (27 real scripts): `tests/json/build-linux-amd64.sh`,
  `tests/logging/build-linux-amd64.sh`,
  `tests/math/build-linux-amd64.sh`,
  `tests/math/build-linux-amd64-avx2.sh`,
  `tests/math/build-linux-amd64-sse.sh`,
  `tests/memory/build-linux-amd64.sh`,
  `tests/network/build-linux-amd64.sh`,
  `tests/network-server/build-linux-amd64.sh`,
  `tests/object-pool/build-linux-amd64.sh`,
  `tests/path_type/build-linux-amd64.sh`,
  `tests/platform/build-linux-amd64.sh`,
  `tests/process/build-linux-amd64.sh`,
  `tests/rbtree/build-linux-amd64.sh`, `tests/set/build-linux-amd64.sh`,
  `tests/shutdown/build-linux-amd64.sh`,
  `tests/stackprobe/build-linux-amd64.sh`,
  `tests/startup/build-linux-amd64.sh`, `tests/stream/build-linux-amd64.sh`,
  `tests/stringConversion/build-linux-amd64.sh`,
  `tests/stringOperations/build-linux-amd64.sh`,
  `tests/stringSubstring/build-linux-amd64.sh`,
  `tests/stringTemplate/build-linux-amd64.sh`,
  `tests/sync/build-linux-amd64.sh`,
  `tests/thread-pool/build-linux-amd64.sh`, `tests/tls/build-linux-amd64.sh`,
  `tests/trace/build-linux-amd64.sh` and `tests/tsv/build-linux-amd64.sh`.
  Verify each listed script (including the three math variant scripts and every
  `-c` object compile, helper link and main link) carries both flags alongside
  `-ffreestanding` and `-Os`, and each listed suite builds with its Linux script
  and its generated `test` entry exits 0 from its suite directory.
- [x] 2.7 Add both flags to every compiler invocation (main, helper and `-c`
  invocation) of Windows batch A (26 real scripts):
  `tests/archive/build-windows-amd64.bat`,
  `tests/async/build-windows-amd64.bat`,
  `tests/bignumber/build-windows-amd64.bat`,
  `tests/collections/build-windows-amd64.bat`,
  `tests/compression/build-windows-amd64.bat`,
  `tests/compute/build-windows-amd64.bat`,
  `tests/config/build-windows-amd64.bat`,
  `tests/console/build-windows-amd64.bat`,
  `tests/crypto/build-windows-amd64.bat`, `tests/dns/build-windows-amd64.bat`,
  `tests/error/build-windows-amd64.bat`,
  `tests/file_exists/build-windows-amd64.bat`,
  `tests/file_large/build-windows-amd64.bat`,
  `tests/file_permission/build-windows-amd64.bat`,
  `tests/fileAppend/build-windows-amd64.bat`,
  `tests/fileAppendRing/build-windows-amd64.bat`,
  `tests/fileHandle/build-windows-amd64.bat`,
  `tests/fileLock/build-windows-amd64.bat`,
  `tests/fileRead/build-windows-amd64.bat`,
  `tests/filesystem/build-windows-amd64.bat`,
  `tests/fileWrite/build-windows-amd64.bat`,
  `tests/freestanding/build-windows-amd64.bat`,
  `tests/gguf/build-windows-amd64.bat`, `tests/hashmap/build-windows-amd64.bat`,
  `tests/http/build-windows-amd64.bat` and
  `tests/json/build-windows-amd64.bat`. Verify each listed script has both
  flags on every compiler invocation alongside `-ffreestanding` and `-Os`, and
  each listed suite builds with its Windows script and its `test.exe` entry
  exits 0 from its suite directory.
- [x] 2.8 Add both flags to every compiler invocation (main, helper and `-c`
  invocation) of Windows batch B (26 real scripts):
  `tests/logging/build-windows-amd64.bat`,
  `tests/math/build-windows-amd64.bat`,
  `tests/math/build-windows-amd64-avx2.bat`,
  `tests/math/build-windows-amd64-sse.bat`,
  `tests/memory/build-windows-amd64.bat`,
  `tests/network/build-windows-amd64.bat`,
  `tests/network-server/build-windows-amd64.bat`,
  `tests/object-pool/build-windows-amd64.bat`,
  `tests/path_type/build-windows-amd64.bat`,
  `tests/platform/build-windows-amd64.bat`,
  `tests/process/build-windows-amd64.bat`,
  `tests/rbtree/build-windows-amd64.bat`,
  `tests/set/build-windows-amd64.bat`,
  `tests/shutdown/build-windows-amd64.bat`,
  `tests/stackprobe/build-windows-amd64.bat`,
  `tests/startup/build-windows-amd64.bat`,
  `tests/stream/build-windows-amd64.bat`,
  `tests/stringConversion/build-windows-amd64.bat`,
  `tests/stringOperations/build-windows-amd64.bat`,
  `tests/stringSubstring/build-windows-amd64.bat`,
  `tests/stringTemplate/build-windows-amd64.bat`,
  `tests/sync/build-windows-amd64.bat`,
  `tests/thread-pool/build-windows-amd64.bat`,
  `tests/tls/build-windows-amd64.bat`, `tests/trace/build-windows-amd64.bat`
  and `tests/tsv/build-windows-amd64.bat`. Verify each listed script (including
  helper links such as `argv_child`/`startup_argv_child`, the three `path_type`
  executables, the three math variant scripts and every `-c` object compile)
  carries both flags alongside `-ffreestanding` and `-Os`, and each listed
  suite builds with its Windows script and exits 0 via `test.exe` or `test.bat`
  (`path_type`) from its suite directory.
- [x] 2.9 Verify the full script inventory: all 106 real test build scripts
  (54 Linux `.sh`, 52 Windows `.bat`) include `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns` on every compiler invocation (main link,
  helper link, `-c` object compile) in addition to `-ffreestanding` and `-Os`;
  the five Linux-only Windows placeholder scripts
  (`file_concurrent`, `file_durability`, `file_notification`, `file_overflow`,
  `file_page_size` `build-windows-amd64.bat`) remain unchanged with no compiler
  invocation and no flags. If any suite build fails with an undefined
  `memcpy`/`memset`/`memmove`/`memcmp` reference, rewrite that test source to
  use the matching `fun_memory_*` primitive (never reintroduce startup
  intrinsics), record the file, and re-verify the suite after the fix. Verify
  by an automated grep/inventory over `tests/` and by confirming all 111
  reported scripts are classified as 106 real with flags and 5 untouched
  placeholders, and no script contains `-fbuiltin`,
  `-ftree-loop-distribute-patterns`, an unquoted inline caret escape in a
  batch script, or a compiler token starting with `@`; `git diff --stat` shows
  no unexpected test-source changes.

## 3. Policy gate, canonical table, fixtures and documentation

- [x] 3.1 Add the three single-valued keys
  `build_compile_required_optimization_flag=-Os`,
  `build_compile_required_no_builtin_flag=-fno-builtin` and
  `build_compile_required_no_tree_loop_distribute_patterns_flag=-fno-tree-loop-distribute-patterns`
  to `scripts/test-stdlib-policy.txt` next to the compile required flag, and
  add `build_forbidden_flag=-fbuiltin` and
  `build_forbidden_flag=-ftree-loop-distribute-patterns` to the repeatable
  forbidden-flag list so both gates reject the positive synthesis-enabling
  flags with `build-forbidden-flag`. Verify each key appears exactly once, the
  file stays LF-only, and (after tasks 3.2/3.3) both gates parse all three and
  reject an alternate table that repeats any of them.
- [x] 3.2 Update `check-test-stdlib.sh`: add
  `build_compile_required_optimization_flag`,
  `build_compile_required_no_builtin_flag` and
  `build_compile_required_no_tree_loop_distribute_patterns_flag` to
  `known_keys` and `is_single_key`, parse them into the compiler-invocation
  check state, and in `bp_check_invocation` require every compiler invocation
  (object-only `-c`, helper link and main link) to carry exactly one
  optimization flag token equal to the configured value (`-Os`) with no other
  optimization flag token (`-O`, `-O0`, `-O1`, `-O2`, `-O3`, `-Og`, `-Os`,
  `-Ofast`, or any other `-O*` token), reporting `build-missing-os` when
  missing, different or duplicated/conflicting, AND require both configured
  codegen flag tokens (`-fno-builtin` and `-fno-tree-loop-distribute-patterns`)
  on every invocation, reporting the distinct `build-missing-no-builtin` or
  `build-missing-no-tree-loop-distribute-patterns` when either is missing.
  Verify with temporary scan roots: a script missing `-Os` reports
  `tests/case/build-linux-amd64.sh:build-missing-os`; each of `-O0`, `-O2`,
  `-Og`, bare `-O`, `-Ofast`, another `-O*` token (for example `-Oz`),
  conflicting `-Os -O2` and duplicate `-Os -Os` reports `build-missing-os`;
  missing `-fno-builtin` reports `build-missing-no-builtin`, missing
  `-fno-tree-loop-distribute-patterns` reports
  `build-missing-no-tree-loop-distribute-patterns`, and missing both reports
  both findings; all required flags pass for main link, helper link and `-c`
  object compile; a failing `-c` object compile missing `-Os` or either codegen
  flag and a failing helper link invocation missing `-Os` or either codegen
  flag while the main link is compliant each report the applicable distinct
  finding; invocations containing `-fbuiltin` or
  `-ftree-loop-distribute-patterns` (alone, or alongside the corresponding
  `-fno-builtin`/`-fno-tree-loop-distribute-patterns` in either order, or
  together) report `build-forbidden-flag`; script-wide unquoted inline batch
  caret escapes (`-f^builtin`, `-ftree-loop-distribute-^patterns`,
  `echo hello^world`, and a caret followed by trailing spaces/tabs) report
  `build-unsupported-construct` while a trailing unquoted final-character caret
  without trailing whitespace remains accepted and joins lines (including
  `-f^` newline `builtin` becoming `-fbuiltin` -> `build-forbidden-flag`), and
  quoted literal caret including at end of line stays literal; batch scalar
  values containing `^`/`"` or unbalanced expanded quote state report
  `build-unsupported-construct`; multi-token batch command words
  (`set CC=gcc -fno-builtin` plus `%CC% ...`) report
  `build-unsupported-construct`; shell unquoted `{`/`}` outside `${...}`
  (`{@,@}flags.rsp`, `{-fbuiltin,test.c}`) report
  `build-unsupported-construct`; a shell or batch compiler invocation token
  starting with `@` (`@flags.rsp`) reports `build-unsupported-construct`; every
  shell/batch command line (including inert lines) with unsupported unquoted
  single `&`/`|`, redirection outside confined heredoc, grouping parentheses
  outside supported array/canonical assignment/inert batch `if` block forms,
  extra leading `@`, or `call`/`eval`/`source`/`.`/`exec` wrapper reports
  `build-unsupported-construct`; `--rules` with alternate
  optimization/codegen values applies those values (original tokens then report
  the corresponding findings); a repeated key for any of the three
  single-valued keys is rejected non-zero; the clean tree exits 0 with the
  existing audited-file/script counts.
- [x] 3.3 Update `check-test-stdlib.ps1` with the same known/single-valued key
  handling and `build-missing-os`/`build-missing-no-builtin`/
  `build-missing-no-tree-loop-distribute-patterns`/`build-forbidden-flag`
  detection for shell and batch compiler invocations (main, object-only `-c`
  and helper links), and alternate `-Rules` tables. Verify the clean tree exits
  0 and all temporary cases from task 3.2 (missing `-Os`, `-O0`/`-O2`/`-Og`,
  bare `-O`, `-Ofast`/other `-O*`, conflicting `-Os -O2`, duplicate `-Os -Os`,
  missing `-fno-builtin`, missing `-fno-tree-loop-distribute-patterns`, missing
  both codegen flags, positive `-fbuiltin`/`-ftree-loop-distribute-patterns`
  alone and alongside the negative flags in both orders, failing `-c` object
  compile and failing helper link for the optimization/codegen classes,
  script-wide batch unquoted inline caret escapes `-f^builtin`,
  `-ftree-loop-distribute-^patterns`, inert-line `echo hello^world` and
  trailing-space caret all reporting `build-unsupported-construct`, quoted
  literal caret accepted, `-f^` newline `builtin` continuation reporting
  `build-forbidden-flag`, batch quoted-caret/quote-only/unbalanced scalar
  values and multi-token `%CC%` command words reporting
  `build-unsupported-construct`, shell brace expansion reporting
  `build-unsupported-construct`, shell+batch `@flags.rsp` tokens reporting
  `build-unsupported-construct`, and shell/batch inert and compiler lines with
  unquoted single `&`/`|`, non-heredoc redirection, unsupported grouping,
  double-leading `@` or `call`/`eval` wrappers reporting
  `build-unsupported-construct`, while allowed shell `&&`/`||`, arrays,
  canonical `SCRIPT_DIR`/`PROJECT_ROOT`, heredoc and batch multiline `if`
  blocks still pass; alternate optimization/codegen values, and repeated
  single-valued key rejection for each of the three keys) produce identical
  verdicts, paths and rule names on Windows and POSIX.
- [x] 3.4 Update the parity fixture corpus
  `scripts/test-stdlib-policy-cases/` and `manifest.tsv`: add `-Os`,
  `-fno-builtin` and `-fno-tree-loop-distribute-patterns` to every compiler
  invocation in the 50 existing build-script fixtures that invoke `gcc` (32
  shell `.fixture` files and 18 batch `.fixture` files; the current fixtures
  have no `-O*` or codegen flags, so this is an addition, not a replacement) so
  all existing expected exit codes and findings stay unchanged; add failing
  fixtures covering a Linux script missing `-Os`
  (`fail-missing-os-linux`), a Windows script missing `-Os`
  (`fail-missing-os-windows`), Linux `-O0` (`fail-wrong-optimization-linux`),
  Windows `-Os -O2` (`fail-conflicting-optimization-windows`), Linux bare `-O`
  (`fail-bare-optimization-linux`), Windows duplicate `-Os -Os`
  (`fail-duplicate-optimization-windows`), Linux `-Ofast`
  (`fail-ofast-optimization-linux`), Windows another `-O*` such as `-Oz`
  (`fail-arbitrary-optimization-windows`), a failing Linux object-only `-c`
  invocation missing `-Os` with otherwise valid freestanding/codegen flags
  (`fail-object-compile-missing-os-linux`), a failing Windows helper-link
  invocation missing `-Os` with a compliant main link
  (`fail-helper-link-missing-os-windows`), a Linux script missing
  `-fno-builtin` with `-Os` and `-fno-tree-loop-distribute-patterns` present
  (`fail-missing-no-builtin-linux`, expecting
  `<script-path>:build-missing-no-builtin`), and a Windows script missing
  `-fno-tree-loop-distribute-patterns` with `-Os` and `-fno-builtin` present
  (`fail-missing-no-tree-loop-distribute-patterns-windows`, expecting
  `<script-path>:build-missing-no-tree-loop-distribute-patterns`), each with a
  valid test source where needed; ensure passing script fixtures include all
  three flags and no positive forbidden flag. Add four forbidden-positive-flag
  fixtures with each positive flag placed alongside the required negative flags,
  each expecting `<script-path>:build-forbidden-flag`:
  `fail-forbidden-flag-fbuiltin-linux`,
  `fail-forbidden-flag-fbuiltin-windows`,
  `fail-forbidden-flag-tree-loop-distribute-linux` and
  `fail-forbidden-flag-tree-loop-distribute-windows`. Add bounded-grammar
  bypass fixtures: batch scripts using unquoted inline caret escapes
  `fail-unsupported-caret-fbuiltin-windows` (`-f^builtin`) and
  `fail-unsupported-caret-tree-loop-windows`
  (`-ftree-loop-distribute-^patterns`), plus shell and batch response-file
  fixtures `fail-unsupported-response-file-linux` and
  `fail-unsupported-response-file-windows` passing `@flags.rsp` to GCC,
  each carrying otherwise valid required flags and expecting
  `<script-path>:build-unsupported-construct` (with a valid test source where
  needed). Add strict-grammar shell+batch fixtures:
  `fail-multiword-cc-response-shell` and `fail-multiword-cc-response-batch`
  (multi-token `CC` plus `@flags.rsp` expecting
  `build-unsupported-construct`), `fail-batch-inert-inline-caret` (`echo
  hello^world` plus valid gcc expecting `build-unsupported-construct`),
  `fail-batch-scalar-quoted-caret`, `fail-batch-scalar-quote-only` and
  `fail-batch-scalar-unbalanced-quote` expecting `build-unsupported-construct`,
  `fail-batch-continuation-caret-spaces` expecting `build-unsupported-construct`
  and `fail-batch-quoted-caret-continuation` (quoted literal caret; next gcc
  line with `-fbuiltin` expecting `<script-path>:build-forbidden-flag`),
  `fail-brace-response-shell` and `fail-brace-flag-shell` expecting
  `build-unsupported-construct`, and shell+batch fixtures
  `fail-command-single-amp-shell`/`-batch`,
  `fail-command-single-pipe-shell`/`-batch`,
  `fail-command-redirection-shell`/`-batch`,
  `fail-command-parentheses-shell`/`-batch`, `fail-command-double-at-batch`,
  `fail-command-wrapper-call-batch` and `fail-command-wrapper-eval-shell`
  expecting `build-unsupported-construct`. When adding manifest rows, keep
  `manifest.tsv` line endings
  consistent with its existing file convention and normalize incidental mixed
  CRLF/LF line endings introduced by editors so the `-text`-pinned manifest
  does not carry accidental line-ending churn. Verify both gates run
  `--parity`/`-Parity` over the full corpus with identical results for every
  manifest case, `check-format.sh`/`check-format.bat` neither select nor
  rewrite any `.fixture` file, and `.gitattributes` still pins fixture bytes.
- [x] 3.5 Verify both runners' existing gate preflight rejects the new rules
  before any suite runs: create temporary suites with a valid `cli_main` source
  and a compiler-invoking build script that (a) omits `-Os`, (b) omits
  `-fno-builtin`, (c) omits `-fno-tree-loop-distribute-patterns`, (d) carries
  `-fbuiltin` or `-ftree-loop-distribute-patterns` alongside otherwise valid
  required flags, (e) uses an unquoted inline batch caret escape such as
  `-f^builtin` or `-ftree-loop-distribute-^patterns`, (f) passes an
  `@flags.rsp` token on a shell or batch compiler invocation, (g) uses a
  multi-token batch command word (`set CC=gcc -fno-builtin` plus `%CC%`),
  quote/caret-bearing batch scalar, shell brace expansion, or an unquoted
  single `&`/`|`, non-heredoc redirection, unsupported grouping, double-leading
  `@` or `call`/`eval` wrapper on any command line; run the Linux and Windows
  runners (the gate must fail fast before the suite phase), and confirm each
  reports the temporary script path with `build-missing-os`,
  `build-missing-no-builtin`, `build-missing-no-tree-loop-distribute-patterns`,
  `build-forbidden-flag` or `build-unsupported-construct` respectively and
  exits non-zero while executing no suite build or test entry point; remove
  the temporary suites afterward. Clean tree gate commands pass with all new
  rules active and all 111 scripts accepted.
- [x] 3.6 Update `AGENTS.md` and `README.md`: in `AGENTS.md`, replace the
  startup memory intrinsics bullet with the no-intrinsics rule and the
  `-Os`/`-fno-builtin`/`-fno-tree-loop-distribute-patterns`/`fun_memory_*`
  guidance, explaining that the two codegen flags prevent optimizer synthesis
  of byte loops into `mem*` calls; add all three flags to the freestanding test
  binary policy; add
  `build_compile_required_optimization_flag`,
  `build_compile_required_no_builtin_flag` and
  `build_compile_required_no_tree_loop_distribute_patterns_flag` to the
  single-valued canonical table key list and `build-missing-os`,
  `build-missing-no-builtin` and
  `build-missing-no-tree-loop-distribute-patterns` to the gate finding list;
  describe that tests compile with all three flags and that any residual
  GCC-emitted undefined `mem*` reference is fixed in test code via the
  matching `fun_memory_*` primitive, never by reintroducing startup intrinsics;
  keep the `tests/freestanding` regression description limited to clock, TLS
  and thread pool. Document `-fbuiltin` and `-ftree-loop-distribute-patterns`
  as forbidden synthesis-enabling flags (`build_forbidden_flag`, rejected with
  `build-forbidden-flag`) even alongside the required negative flags, and
  document the strict script-wide bounded-grammar rejections as
  `build-unsupported-construct`: unquoted inline batch caret escapes anywhere
  before inert skipping (only trailing unquoted final-character caret without
  trailing whitespace is continuation; quoted caret literal), batch scalar
  values with `^`/`"` or unbalanced expanded quotes, multi-token batch command
  words, shell unquoted `{`/`}` brace expansion outside `${...}`, `@`-prefixed
  GCC response-file tokens on shell and batch, and every shell/batch command
  line (including inert lines) with unsupported unquoted single `&`/`|`,
  redirection outside confined heredoc, grouping parentheses outside supported
  array/canonical assignment/inert batch `if` forms, extra leading `@`, or
  `call`/`eval`/`source`/`.`/`exec` wrappers. In `README.md`, correct the stale
  note near line 683 claiming "All stdlib functions (memcpy, memset, etc.) are
  implemented in `arch/*/` using custom implementations" so it accurately
  describes the `fun_memory_*` primitives in the memory module and the absence
  of startup memory intrinsics; note that
  `-fbuiltin`/`-ftree-loop-distribute-patterns` are rejected with
  `build-forbidden-flag` and that the strict bounded-grammar caret/brace/
  multi-token/multi-command/response-file cases are rejected with
  `build-unsupported-construct`. Verify the old `AGENTS.md`
  startup-memory-intrinsics claims and the stale README claim are absent,
  every documented path/command exists, and the documented keys/findings match
  the canonical table and both gate scripts.
- [x] 3.7 Run format and build-script hygiene checks on the updated tree:
  `./check-format.sh` (or `check-format.bat` on Windows) and
  `./check-build-scripts.sh`; confirm both exit 0, `.fixture` payloads are
  neither selected nor rewritten, all 111 scripts still pass the bounded
  grammar/hygiene rules after flag additions, touched `.sh` files remain LF,
  touched `.bat` files remain CRLF in the worktree (index normalized LF), and
  script executable bits are unchanged (for example inspect
  `git ls-files --eol 'tests/*/build-*'` and `git diff --check`).
- [x] 3.8 Resolve SEC-R2-01/02 bounded-grammar bypasses: in both gates'
  batch normalization reject unquoted inline caret escapes other than a
  trailing line-continuation caret and in both gates' invocation checks reject
  compiler invocation tokens starting with `@` as `build-unsupported-construct`
  (main/helper/`-c`, shell and batch); add the four shell+batch parity fixtures
  from task 3.4 and update AGENTS.md/README.md wording from task 3.6. Verify
  with temporary roots and parity: `-f^builtin` and
  `-ftree-loop-distribute-^patterns` in batch report
  `<path>:build-unsupported-construct`, `@flags.rsp` in shell and batch
  reports `<path>:build-unsupported-construct`, trailing `^` continuations and
  all existing 111 scripts still pass, both gates agree identically, format
  and build-script checks pass, and
  `openspec validate "tests-os-no-startup-intrinsics" --strict` passes.
- [x] 3.9 Resolve REVIEW-R3-01/02 and SEC-R3-01..04 strict grammar gaps:
  implement quote-aware validation on every surviving shell and batch command
  line (including inert/assignment/non-compiler lines) before skipping inert
  commands; reject batch multi-token variable-expanded command words,
  script-wide unquoted inline batch carets (continuation only unquoted final
  character with no trailing spaces/tabs; quoted literal; caret inside open
  quote not continuation), batch scalar values with `^`/`"` or unbalanced
  expanded quotes, shell unquoted `{`/`}` outside `${...}`, and every-line
  unsupported unquoted single `&`/`|`, redirection outside confined heredoc,
  grouping parentheses outside shell array/canonical `SCRIPT_DIR`/
  `PROJECT_ROOT` assignment and batch inert `if` block forms, extra leading
  `@`, and `call`/`eval`/`source`/`.`/`exec`/nested-shell wrappers, all as
  `build-unsupported-construct`; adjust any checked-in scripts that rely on
  now-rejected syntax (e.g. batch pipeline/redirect or inline `if ... & ...`
  grouping) to supported grammar, add the shell+batch parity fixtures from task
  3.4 (multi-token CC, inert caret, scalar/continuation cases, shell braces,
  all command-line metacharacter/grouping/redirection/wrapper cases), and
  update AGENTS.md/README.md wording from task 3.6. Verify with temporary
  roots on both gates (identical verdicts/paths/rules for every new case,
  quoted caret and allowed shell `&&`/`||`/array/SCRIPT_DIR/heredoc and batch
  multiline `if` still pass), clean tree gates and parity pass with all 111
  scripts accepted, format/build-script checks pass, and
  `openspec validate "tests-os-no-startup-intrinsics" --strict` passes.
- [x] 3.10 Resolve REVIEW-R4-01..06 and SEC-R4-01..05 in both gates and
  fixtures: reject shell assignment-prefixed commands (any unquoted whitespace
  after an assignment RHS followed by a command tail, direct `A=1 gcc ...` or
  variable-expanded `C=gcc` + `A=1 $C ...`) as `build-unsupported-construct`
  without collapsing them into scalars; reject shell assignments to `IFS`
  (`IFS=,`); reject unquoted shell array expansions (`${ARR[@]}`/`${ARR[*]}`)
  requiring quoted `"${ARR[@]}"`/`"${ARR[*]}"`; reject array-to-scalar
  reassignment (`X=(a b)` then `X=plain`) identically on both gates; restrict
  batch single-line `if` command tails to the safe literal whitelist (block
  opener `if ... (` allowed with body lines validated normally, literal `echo`
  and literal `exit /b <N>` allowed; variable-expanded/compiler tails such as
  `if 1==1 %C% ...` or `if exist test.c %CC% ... @flags.rsp` rejected as
  `build-unsupported-construct`); never join a trailing `^` on a batch `REM`
  line as continuation, reject the `REM` caret as `build-unsupported-construct`
  and audit the next physical line as its own command. Add shell+batch parity
  fixtures: `fail-shell-assign-prefix-direct`,
  `fail-shell-assign-prefix-var`, `fail-shell-assign-prefix-response`,
  `fail-shell-ifs-assignment`, `fail-shell-array-scalar-reassign`,
  `fail-shell-unquoted-array-at`, `fail-shell-unquoted-array-star`,
  `fail-batch-if-var-compiler`, `fail-batch-if-response`,
  `fail-batch-rem-caret` (REM trailing caret followed by gcc with `-fbuiltin`,
  expecting `tests/case/build-windows-amd64.bat:build-forbidden-flag;
  tests/case/build-windows-amd64.bat:build-unsupported-construct`), plus a
  passing fixture for allowed batch block opener/literal safe `echo`/`exit /b`
  tails; each failing fixture carries otherwise valid required flags and a
  valid test source where needed. Rename all 21 new round-03 build-script
  payloads to `build-*.sh.fixture`/`build-*.bat.fixture` so every parity payload
  has the `.fixture` suffix, and remove the stray markdown backticks from the
  compiler lines in `fail-batch-scalar-quote-only` and
  `fail-batch-scalar-quoted-caret`. Update AGENTS.md/README.md wording for
  these rules and fixture-suffix rule. Verify with temporary roots on both
  gates (identical verdicts/paths/rules for all new cases, allowed shell
  `&&`/`||`/quoted arrays/canonical `SCRIPT_DIR`/heredoc and batch safe `if`
  forms still pass), rewrite any real script using unquoted array expansion to
  quoted form, run clean tree gates and parity with all 111 scripts accepted,
  confirm no non-`.fixture` payload remains under the cases tree, run
  `check-format.sh`/`check-format.bat` and `check-build-scripts.sh`, and run
  `openspec validate "tests-os-no-startup-intrinsics" --strict`.

## QA gate expectations

- Run the full platform test matrix (`./run-tests-linux-amd64.sh` and the
  Windows runner) on a clean tree and confirm every suite passes, including
  `tests/freestanding` and all suites moved to `-Os` with `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns`, with zero failures and no unresolved
  `mem*` symbols in any freshly built test binary.
- Run `./check-test-stdlib.sh` and `./check-test-stdlib.ps1` on the clean tree
  and in parity mode; confirm identical verdicts/paths/rules, all 111 build
  scripts accepted with the `-Os`/`-fno-builtin`/
  `-fno-tree-loop-distribute-patterns` rules active, and every new
  optimization, codegen, forbidden-positive-flag and strict bounded-grammar
  parity case present (including shell and batch
  `-fbuiltin`/`-ftree-loop-distribute-patterns`, caret/scalar/multi-token/
  brace/`@flags.rsp`, shell assignment-prefix/IFS/array, batch `if`/REM and
  every-line metacharacter/grouping/redirection/wrapper fixtures, all payloads
  `.fixture`-suffixed with literal script syntax), and all checked-in scripts
  accepted after any strict-grammar rewrite.
- Run the Linux and Windows demo runners and confirm all demos that ran pass
  with the startup memory intrinsics removed (expected skip counts unchanged).
- Run `./check-format.sh` / `check-format.bat` (or format then check) and
  `./check-build-scripts.sh`; fix any formatting or hygiene failures and
  confirm `.fixture` parity payloads are neither selected nor rewritten.
- Re-vendor the library into `../fundamental-cli` with its re-vendor script
  (`vendor-fundamental.bat` and `./vendor-fundamental.sh` as applicable),
  confirm the vendored `arch/startup/linux-amd64/linux.c` and
  `arch/startup/windows-amd64/windows.c` contain no memory intrinsic
  definitions and the vendored tree contains no `tests/` scaffolding, then run
  `smoke-test-windows-amd64.bat` and `smoke-test-linux-amd64.sh`; the recorded
  outcome is in the Pre-push gate evidence section below (Windows PASS 19/0;
  Linux vendored library PASS 21/0 on clean pre-dependency `5c2b577`; workspace
  consumer Linux smoke failure is unrelated consumer regression #9/#7).
- Run `openspec validate "tests-os-no-startup-intrinsics" --strict` and confirm
  it passes.

## Workflow follow-up

- Archive the change with `openspec archive tests-os-no-startup-intrinsics`
  after review, QA and security gates are satisfied; let the CLI move the
  change and sync specs.
- Verify archived specs reflect the removed startup memory-intrinsics
  requirement and the new `-Os`/anti-synthesis flags/rewrite rules, then commit
  and push per the project pre-push checklist.

## Pre-push gate evidence (consumer re-vendor)

- Consumer: `C:\Users\nsimi\workspaces-win\fundamental-cli`, branch `main`,
  HEAD `2aa38dc` ("Re-vendor fundamental: freestanding test policy and startup
  intrinsics"; parent `c4d8dd7`).
- Vendor result: `vendor-fundamental.bat` exited 0. Vendored
  `vendor/fundamental/arch/startup/linux-amd64/linux.c` and
  `vendor/fundamental/arch/startup/windows-amd64/windows.c` SHA-256 hashes
  match the `fundamental` working copies. The vendored startup files contain
  zero `memcpy`/`memset`/`memmove`/`memcmp` definitions. `tests/test_sys` is
  not vendored.
- Smoke tests: Windows `smoke-test-windows-amd64.bat` PASS 19/0. Linux
  `smoke-test-linux-amd64.sh` in the workspace consumer FAILED at
  `[INIT] Run: fun init` with
  `Error: fundamental: GitHub dependency file operation failed` (consumer
  committed dependency-commands regression `9bebc35`; the failure occurs
  before vendored library use). A clean `git archive 5c2b577` consumer copy
  with this change's re-vendored `fundamental` copied into
  `vendor/fundamental` passed Linux smoke 21/0. The same consumer-side
  limitation is recorded in prior changes and references consumer issues #9/#7;
  no consumer repair was made.
- Outcome: Windows PASS 19/0; Linux vendored library PASS 21/0 on clean
  pre-dependency `5c2b577`; the workspace consumer Linux smoke failure is an
  unrelated consumer regression (#9/#7).
