# Proposal: tests-os-no-startup-intrinsics

## Why

The previous `freestanding-test-policy` change provided `memcpy`, `memset`,
`memmove` and `memcmp` in the arch startup units so compiler-emitted calls would
resolve without libgcc, and left tests compiled at `-O0` in many scripts. That
hides memory operations the compiler can emit at normal optimization levels and
keeps four runtime definitions in the startup objects that exist only for the
tests. The follow-up directive is to compile all tests at `-Os` with
`-fno-builtin` and `-fno-tree-loop-distribute-patterns`, remove the startup
memory intrinsics, and make any test that GCC still cannot link rewrite its own
code to use `fun_memory_*` instead of relying on startup intrinsics. The
optimizer recognizes byte loops (for example memset-like loops in tests or
`fun_memory_*`) and can replace them with calls to `mem*` even at `-Os`, so
every test compiler invocation must suppress those transformations.

## What Changes

- **BREAKING** — Remove `memcpy`, `memset`, `memmove` and `memcmp` from
  `arch/startup/linux-amd64/linux.c` and
  `arch/startup/windows-amd64/windows.c`, and remove the asm-label wrappers,
  `run_startup_memory_tests` checks and stale include/comment from
  `tests/freestanding/test.c`; keep the clock, arch-owned TLS and thread-pool
  regression checks.
- Switch every real test build script to `-Os`: replace `-O0` in the 21 scripts
  that use it and add `-Os` to the five real Windows scripts lacking any
  optimization flag (`collections`, `fileLock`, `hashmap`, `rbtree`, `set`) plus
  the Linux `path_type` script. Leave the five Linux-only Windows placeholder
  scripts (`file_concurrent`, `file_durability`, `file_notification`,
  `file_overflow`, `file_page_size`) unchanged with no compiler invocation.
- **BREAKING** — Add `-fno-builtin` and `-fno-tree-loop-distribute-patterns` to
  every compiler invocation of all 106 real test build scripts (54 Linux and 52
  Windows, including helper links and `-c` math variant invocations), so byte
  loops in tests and `fun_memory_*` implementations cannot be synthesized into
  unresolved `mem*` calls; the five Windows placeholders stay untouched.
- Extend the canonical test build-script policy with single-valued keys
  `build_compile_required_optimization_flag=-Os`,
  `build_compile_required_no_builtin_flag=-fno-builtin` and
  `build_compile_required_no_tree_loop_distribute_patterns_flag=-fno-tree-loop-distribute-patterns`
  mapped to findings `build-missing-os`, `build-missing-no-builtin` and
  `build-missing-no-tree-loop-distribute-patterns`: every compiler invocation
  must carry exactly the canonical optimization flag (and no other optimization
  flag) plus both codegen flags. Update both policy gates
  (`check-test-stdlib.sh`, `check-test-stdlib.ps1`), the canonical rule table,
  and the parity fixture corpus/manifest (add all three flags to every existing
  compiler-invocation fixture, add missing/wrong-optimization failing cases and
  negative fixtures for missing `-fno-builtin` and missing
  `-fno-tree-loop-distribute-patterns`). Also add GCC's synthesis-enabling
  positive counterparts `-fbuiltin` and `-ftree-loop-distribute-patterns` to
  the repeatable `build_forbidden_flag` list and reject them anywhere in a
  compiler invocation with `build-forbidden-flag` (even alongside the required
  negative flags, since GCC last-option-wins would otherwise re-enable
  synthesis), with shell and batch parity fixtures for both flags. Close
  bounded-grammar bypasses with strict script-wide validation as
  `build-unsupported-construct` on both gates: reject unquoted inline batch
  caret escapes anywhere in the script (only a trailing unquoted caret as the
  final line character without trailing spaces/tabs is continuation; quoted
  caret is literal), batch scalar values containing `^`/`"` or unbalanced
  expanded quotes, multi-token batch command words such as
  `set CC=gcc -fno-builtin` plus `%CC%`, shell unquoted `{`/`}` brace expansion
  outside `${...}`, and `@`-prefixed GCC response-file tokens; validate every
  shell/batch command line (including inert lines) for unsupported unquoted
  single `&`/`|`, redirection outside confined heredoc, grouping parentheses
  outside supported array/canonical assignment/inert batch `if` forms, extra
  leading `@`, and command-executing wrappers such as `call`/`eval`/`source`/
  `exec`, with shell+batch parity fixtures for every case. Also reject shell
  assignment-prefixed commands (`VAR=x cmd ...`) and `IFS` assignments, reject
  unquoted shell array expansion (`${ARR[@]}`/`${ARR[*]}`) and array-to-scalar
  reassignment, restrict batch single-line `if` command tails to literal safe
  tails/block opener (`echo`, `exit /b N`) while rejecting variable-expanded
  or compiler tails, do not join trailing `^` on batch `REM` lines (reject the
  REM caret and audit the next line separately), and require every parity
  payload to use the `.fixture` suffix with valid literal script content
  (rename the 21 new build-script payloads and remove stray fixture
  backticks).
- Document and specify the deferred-resolution rule: if GCC at `-Os` still
  emits an undefined `mem*` reference for a test, rewrite the test source to
  use `fun_memory_*` equivalents; do not reintroduce startup memory intrinsics.
  No such test remains in the current tree after removing the deliberate
  `tests/freestanding` wrappers.
- Update `AGENTS.md`, `README.md` and the OpenSpec capabilities to remove the
  startup memory-intrinsics requirement, require `-Os`, `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns` for tests, add the `build-missing-*`
  gate rules and forbidden-flag rejection for `-fbuiltin`/
  `-ftree-loop-distribute-patterns`, document the `fun_memory_*` rewrite rule
  and strict script-wide bounded-grammar rejections (batch caret/scalar/
  multi-token rules, shell braces, every-line metacharacters/grouping/
  redirection/wrappers and `@` response files); correct the stale `README.md`
  note near line 683 claiming all stdlib functions (`memcpy`, `memset`, etc.)
  are implemented in `arch/*/`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `freestanding-runtime`: remove startup-provided memory intrinsics and the
  corresponding regression scenario; keep the clock/TLS/thread-pool runtime
  regression; state that startup units define no memory intrinsics.
- `test-stdlib-cleanup`: enforce the canonical `-Os`, `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns` flags through the rule table and gate
  findings `build-missing-os`, `build-missing-no-builtin` and
  `build-missing-no-tree-loop-distribute-patterns`; add `-fbuiltin` and
  `-ftree-loop-distribute-patterns` to `build_forbidden_flag` with
  `build-forbidden-flag`; add strict script-wide bounded-grammar rejection
  (batch carets/continuations/scalar values/multi-token command words/`REM`
  carets and single-line `if` tails, shell brace expansion, shell
  assignment-prefixed commands/`IFS`/array rules, every-line
  metacharacters/grouping/redirection/wrappers and `@` response-file tokens)
  with `build-unsupported-construct`; enforce `.fixture` payload suffix and
  literal fixture syntax; add the test-source rewrite rule to `fun_memory_*`
  instead of startup intrinsics and require codegen flags that prevent
  byte-loop synthesis; update canonical table, gate and parity fixture
  requirements.
- `build-script-hygiene`: require `-Os`, `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns` on every compiler invocation, including
  helpers and object-only compiles; reject missing or other optimization flags
  with `build-missing-os`, missing codegen flags with the distinct codegen-flag
  findings, the positive synthesis-enabling flags `-fbuiltin`/
  `-ftree-loop-distribute-patterns` with `build-forbidden-flag` in any order,
  and all strict script-wide bounded-grammar violations (batch
  carets/scalars/multi-token words/`REM` carets/`if` tails, shell assignment
  prefixes/`IFS`/array rules/braces, every-line metacharacters/grouping/
  redirection/wrappers and `@` response files) with
  `build-unsupported-construct`; keep no-op placeholders exempt.
- `test-suite-runner`: gate preflight covers the canonical `-Os` and codegen
  flag build-script rules, forbidden synthesis-enabling flags and strict
  bounded-grammar rejection; any missing/non-canonical flag, forbidden positive
  flag, shell assignment-prefixed/`IFS`/array violation, batch `if`-tail/`REM`
  caret/caret/scalar/multi-token construct, shell brace or unsupported
  command-line metacharacter/grouping/redirection/wrapper stops the run before
  any suite builds or executes.

## Impact

- `arch/startup/linux-amd64/linux.c`,
  `arch/startup/windows-amd64/windows.c`: remove the four memory intrinsic
  definitions.
- `tests/freestanding/test.c`: remove startup-memory wrappers/checks; keep
  clock, TLS and thread-pool checks.
- `tests/*/build-*-amd64.{sh,bat}`: 27 real scripts updated to `-Os` (21
  replacing `-O0`, six adding `-Os`); all 106 real scripts (54 Linux, 52
  Windows, including helper links and `-c` math variants) add `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns` to every compiler invocation; five
  Windows placeholders unchanged.
- `scripts/test-stdlib-policy.txt`, `check-test-stdlib.sh`,
  `check-test-stdlib.ps1`, `scripts/test-stdlib-policy-cases/manifest.tsv` and
  fixture scripts: canonical keys/findings/forbidden positive flags and strict
  script-wide bounded-grammar rejections plus parity coverage for `-Os`, both
  codegen flags, `-fbuiltin`/`-ftree-loop-distribute-patterns` and all
  caret/scalar/multi-token/assignment-prefix/IFS/array/if-tail/REM/brace/
  command-line shell+batch fixtures; all case payloads renamed to `.fixture`
  suffix with stray fixture backticks removed.
- `AGENTS.md`: intrinsic/`-Os`/codegen-flags/forbidden-positive-flags/
  strict-bounded-grammar/gate documentation. `README.md`: correct the stale
  line-683 claim that all stdlib functions including `memcpy`/`memset` live in
  `arch/*/` to describe `fun_memory_*` primitives and the absence of startup
  memory intrinsics, and document the strict bounded-grammar rejections
  (batch carets/scalars/multi-token words/`REM` carets/`if` tails, shell
  assignment prefixes/`IFS`/array rules/braces, all-command-line
  metacharacters/grouping/redirection/wrappers). Existing build scripts that
  use now-rejected syntax are adjusted to supported grammar as needed.
- No public library API or behavior change; demos already pass at `-Os` without
  startup intrinsics; no consumer `fundamental-cli` code change required beyond
  re-vendoring.
