# Design

## Context

See `proposal.md` for motivation. The base commit (`698c77ed`) comes from the
`freestanding-test-policy` change, which made every test executable
freestanding and added `memcpy`, `memset`, `memmove` and `memcmp` to both arch
startup units. Many older test scripts still compile at `-O0`; ten suites have
`-O0` on both platforms, `path_type` has it on Windows only, five Windows
scripts have no optimization flag, and the Linux `path_type` script has none.
The five Linux-only Windows placeholders have no compiler invocation.

The explore spike proved on a scratch copy of the base commit that replacing
`-O0` with `-Os` and removing the four intrinsics from both startup units keeps
the full matrices green except `tests/freestanding`, which deliberately
references those symbols through asm-label wrappers. After also adding `-Os`
to the six scripts without an optimization flag and removing the wrapper test
section, those suites and the freestanding regression passed on both
platforms; all demos passed without the intrinsics. No non-test source emits
an unresolved `mem*` call at `-Os` in the current tree.

The optimizer can recognize byte loops (for example memset-like or copy loops
in tests or `fun_memory_*`) and replace them with calls to `memcpy`/`memset`
even at `-Os`. With startup intrinsics removed and no libc/libgcc, such a
synthesized call becomes an unresolved link symbol. Every test compiler
invocation therefore also compiles with `-fno-builtin` and
`-fno-tree-loop-distribute-patterns`, so byte loops cannot be synthesized into
unresolved `mem*` calls.

## Goals / Non-Goals

**Goals:**

- Both startup units contain no `memcpy`, `memset`, `memmove` or `memcmp`
  definitions, and `tests/freestanding` keeps only clock, arch-owned TLS and
  thread-pool checks.
- Every real suite/helper compiler invocation compiles at `-Os` with
  `-fno-builtin` and `-fno-tree-loop-distribute-patterns`, including helper
  links and `-c` math compiles; the five Windows placeholders stay no-op
  scripts.
- The policy gate enforces the canonical optimization and codegen flags
  through single-valued table keys and distinct findings, rejects the positive
  synthesis-enabling flags `-fbuiltin` and `-ftree-loop-distribute-patterns` as
  forbidden flags, and has parity fixtures proving both gates agree.
- The rewrite rule remains as fallback: a test that still causes a
  compiler-emitted `mem*` reference is fixed in test code with `fun_memory_*`,
  never by reintroducing startup intrinsics.
- `AGENTS.md`, `README.md` and the four affected specs match the new policy.

**Non-Goals:**

- No library public API or platform behavior change.
- No demo source changes; demos already link and run at `-Os` without startup
  memory intrinsics, and the QA gate revalidates them.
- No consumer `fundamental-cli` code changes; only re-vendoring and smoke
  verification.
- No changes to the five Linux-only Windows placeholder scripts.
- No rewrite of unrelated runner discovery, audit, or summary behavior.

## Decisions

### Remove startup memory intrinsics with no runtime fallback

Delete the four definitions from `arch/startup/windows-amd64/windows.c` and
`arch/startup/linux-amd64/linux.c`; do not move them to a separate runtime
object or add weak aliases. Keep the startup units responsible only for entry,
argv/env, stack probe and TLS installation. This makes any accidental
compiler-emitted memory operation at `-Os` fail at link time instead of being
silently supplied by the arch layer. An alternative was keeping the
definitions behind a compile-time option, but that would add a configuration
surface that the test policy does not need and would let the dependency
reappear unnoticed.

`tests/freestanding/test.c` loses the four asm-label declarations,
`run_startup_memory_tests()` and its call (plus any include left unused by
that removal). Its remaining checks (timing/clock, main-thread TLS, worker TLS
isolation and thread-pool behavior) are the runtime invariants that still
need direct regression coverage.

The primary fix for compiler-emitted memory calls is the mandatory codegen
flags below (`-fno-builtin` and `-fno-tree-loop-distribute-patterns` on every
compiler invocation), which prevent byte loops from being transformed into
`mem*` calls in the first place. If a test still produces an undefined
reference to one of the four symbols, the fix belongs in that test source: use
the matching `fun_memory_*` primitive (`fun_memory_copy`, `fun_memory_fill` or
`fun_memory_compare`; `fun_memory_copy` already handles overlapping ranges, so
no byte-loop alternative is needed or permitted by the rule). Direct calls to
the banned C names are already rejected by the source policy; the rewrite rule
covers any residual compiler-emitted reference that no source call reveals. No
test currently requires a rewrite after the deliberate `tests/freestanding`
wrappers are removed.

### Compile every real test build script with `-Os` and anti-synthesis flags

Use `-Os` uniformly rather than a per-suite optimization choice: it exposes
optimizer-generated memory operations consistently, keeps binary size and
build time reasonable, and matches the existing majority of test scripts.
Apply `-Os` to every compiler invocation in each script, including object-only
`-c` compiles and helper links:

- Replace `-O0` with `-Os` in the 21 scripts that have it: `config`,
  `file_exists`, `filesystem`, `http`, `json`, `network`, `platform`,
  `startup`, `stringSubstring` and `tsv` (Linux and Windows each), plus
  Windows `path_type`.
- Add `-Os` to the five Windows scripts with no optimization flag:
  `collections`, `fileLock`, `hashmap`, `rbtree`, `set`, and to Linux
  `path_type`.
- Leave the five Windows placeholders unchanged: `file_concurrent`,
  `file_durability`, `file_notification`, `file_overflow` and
  `file_page_size`.

The gate should require the optimization flag on every compiler invocation
regardless of `-c`, because object compiles also emit memory operations. A
no-op placeholder has zero compiler invocations and remains valid.

Add `-fno-builtin` and `-fno-tree-loop-distribute-patterns` to every compiler
invocation of all 106 real test build scripts (54 Linux and 52 Windows,
including helper links and `-c` math variant invocations); the five Linux-only
Windows placeholder scripts remain untouched with no compiler invocation.
`-fno-builtin` disables builtin recognition and expansion, and
`-fno-tree-loop-distribute-patterns` disables loop distribution that turns
memcpy/memset-like loops into library calls; both are needed because either
transformation can synthesize a `mem*` call at `-Os` that `-nostdlib` cannot
resolve without startup intrinsics or libc/libgcc. The same flags also apply
to library units compiled into test binaries (including `fun_memory_*`
implementations) through each script's shared compiler invocation.

### Canonical compile flag keys and findings

Add three single-valued canonical keys to `scripts/test-stdlib-policy.txt`
next to `build_compile_required_flag=-ffreestanding`:

```
build_compile_required_optimization_flag=-Os
build_compile_required_no_builtin_flag=-fno-builtin
build_compile_required_no_tree_loop_distribute_patterns_flag=-fno-tree-loop-distribute-patterns
```

Each uses its own single-valued key because `build_compile_required_flag` is
already single-valued and holding multiple required flag tokens in one value
would complicate token matching and alternate-table overrides. The chained
names keep the existing `build_compile_required_*_flag` convention and give
each rule an independent `--rules`/`-Rules` override and duplicate-key check.
Both gates add all three keys to their known-key and single-valued-key sets, so
a repeated key is rejected exactly like other single-valued duplicates.

Findings: `build-missing-os`, `build-missing-no-builtin` and
`build-missing-no-tree-loop-distribute-patterns`. On every compiler invocation
the gate requires exactly one optimization flag token equal to the canonical
value (`-Os`), and presence of each codegen flag token (`-fno-builtin`,
`-fno-tree-loop-distribute-patterns`). Missing `-Os`, using another
optimization flag (`-O0`, `-O1`, `-O2`, `-O3`, `-Og`, `-Ofast` or bare `-O`),
or combining `-Os` with another optimization token all report
`build-missing-os`. Missing either codegen flag reports its distinct
`build-missing-no-builtin` or `build-missing-no-tree-loop-distribute-patterns`
rule. The codegen flags use the same presence check as `-ffreestanding`;
duplicate occurrences do not change presence, while distinct findings are
deduplicated per `(path, rule)` like all other gate findings. Rejecting
conflicting optimization flags matters because GCC honours the last flag and
`-Os -O2` would otherwise mask non-compliance. The rule uses the same
bounded-grammar invocation tokenization as the other build-script findings and
applies to shell and batch scripts identically, including `-c` and helper
invocations.

Add `-fbuiltin` and `-ftree-loop-distribute-patterns` to the repeatable
canonical `build_forbidden_flag` list alongside `-pthread`,
`-static-libgcc`, `-shared-libgcc`, `-mwindows` and
`-Wl,--subsystem,windows`. They are GCC's positive counterparts to the two
required anti-synthesis flags and re-enable builtin expansion and
loop-distribution-to-library-call transforms. Because GCC applies
last-option-wins, checking only that the required negative flags are present
would let a script append the positive flags (for example `-fno-builtin
-fbuiltin -fno-tree-loop-distribute-patterns
-ftree-loop-distribute-patterns`) and pass the gate while re-enabling the
synthesis being suppressed. The existing forbidden-flag scan already rejects
any token in `build_forbidden_flag` anywhere in a compiler invocation and
reports `build-forbidden-flag`, independent of flag order, so adding the two
values to the list closes the gap with one consistent finding and no new rule
name. Requiring the last occurrence to be negative was rejected because the
canonical list is order-independent, simpler to audit and already used for
other forbidden flags.

Alternatives considered for the required codegen keys: adding codegen flags as
values of a new list-valued key with a generic finding was rejected because
the existing design favors distinct single-valued keys and specific findings
(like the distinct startup/env rules) and the user asked for diagnosable
missing-flag classes; putting them into `build_compile_required_flag` would
break its single-valued contract and alternate-table duplicate checks.

The bounded build-script grammar is strict and script-wide so no command line
can bypass the flag rules without spelling the tokens literally. Every rule
below applies identically on both gates and reports the existing deterministic
`<path>:build-unsupported-construct` finding (no new rule key):

- **Every command line is validated, not just the first word**: all surviving
  shell and batch lines, including inert commands (`echo`, `strip`, etc.),
  assignments, conditionals and non-compiler commands, are lexed quote-aware
  before inert-command skipping. Unsupported unquoted metacharacters,
  grouping, redirection and wrappers are rejected even when no compiler
  invocation follows. In shell scripts `&&` and `||` remain supported
  top-level separators; unquoted single `&` and single `|` are rejected.
  Unquoted `>`/`<` are accepted only in the confined
  `cat > <target> << 'DELIM'`/`<< DELIM` heredoc form. Unquoted parentheses are
  accepted only for supported array assignment syntax (`NAME=(...)`/`[@]`) and
  canonical `SCRIPT_DIR`/`PROJECT_ROOT` `"$(cd ... && pwd)"` assignment forms;
  grouping `(...)` and other command substitutions are rejected. Unquoted `{`
  or `}` outside `${...}` parameter expansion is rejected because bash brace
  expansion could synthesize hidden tokens (for example `{@,@}flags.rsp` or
  `{-fbuiltin,test.c}`); quoted braces remain literal. In batch scripts
  unquoted `&`, `|`, `>`/`<` and grouping parentheses are rejected except the
  already-supported inert `if ... (` block opener and standalone `)` closer
  lines; wrappers such as `(gcc ...)`, extra leading echo suppression (`@@gcc`)
  and command-executing prefixes (`call`, nested `cmd`) are rejected instead
  of auditing their tails.
- **Batch caret and continuation rules are script-wide**: cmd.exe removes an
  unquoted inline caret before invoking GCC, so `-f^builtin`,
  `-ftree-loop-distribute-^patterns`, `-f^^builtin` or caret-escaped `@`
  tokens could bypass the exact-token findings. A batch line continues only
  when an unquoted `^` is the final character of the line with no trailing
  spaces or tabs; that marker is joined during normalization and the joined
  line is then audited normally (so `-f^` newline `builtin` becomes
  `-fbuiltin` and reports `build-forbidden-flag`). Any other unquoted inline
  `^` on any batch line, including inert `echo hello^world` lines and caret
  followed by trailing whitespace, is rejected as
  `build-unsupported-construct` before inert-command skipping. A trailing
  caret inside an open double quote is literal text, not a continuation; the
  next line stays a separate command and is audited. Quoted `^` stays literal.
  Unescaping inline carets into flags was rejected because it would require
  duplicating cmd.exe escape semantics in both gates and could still diverge;
  rejecting the unsupported construct keeps tokenization deterministic and
  identical across gates.
- **Batch scalar values and command words are strict**: batch `set` scalar
  values containing literal `^` or `"` characters are rejected, and an
  expansion that leaves unbalanced quote state is rejected; because stored
  values cannot inject quotes or carets, raw substitution cannot alter the
  scanner's quote/caret state. A batch command word produced by variable
  expansion must be exactly one token: if expansion yields multiple tokens or
  whitespace (for example `set CC=gcc -fno-builtin` followed by
  `%CC% @flags.rsp ...`, which cmd.exe runs as GCC with a hidden response
  file), the command is rejected as `build-unsupported-construct` rather than
  silently treated as an inert/unknown command. The equivalent shell
  multi-token `$CC` form is rejected the same way.
- **GCC response files are rejected in shell and batch**: any compiler
  invocation token starting with `@` (for example `@flags.rsp`, which GCC
  expands) is rejected as `build-unsupported-construct` on main, helper and
  `-c` invocations. Response files can contain `-fbuiltin`,
  `-ftree-loop-distribute-patterns`, `-O3` or any other option and cannot be
  audited without expanding arbitrary files.
- **Shell assignment-prefixed commands, IFS and array rules are strict**:
  a shell line that begins with an assignment is a pure scalar assignment
  only when no unquoted whitespace follows the assignment RHS; any command tail
  after an assignment prefix (for example `A=1 $C ...`, `CFLAGS=-O2 $CC ...
  -fbuiltin` or `CFLAGS=-O2 cc ... @flags.rsp`) is rejected as
  `build-unsupported-construct` instead of being collapsed into a stored
  scalar. Assignments to `IFS` (for example `IFS=,`) are rejected as
  `build-unsupported-construct`, since custom IFS splitting is not modelled.
  Unquoted shell array expansion (`${ARR[@]}` or `${ARR[*]}`) is rejected;
  scripts must use quoted `"${ARR[@]}"`/`"${ARR[*]}"`. Reassigning a name that
  was previously assigned as an array to a scalar (`X=(a b)` then `X=plain`)
  is rejected identically on both gates; the prior divergence where one gate
  accepted and the other rejected it is removed in favor of rejection.
- **Batch single-line `if` tails and `REM` lines are strict**: a batch `if`
  block opener `if ... (` is accepted and its body lines are validated
  normally. A single-line `if` command tail is accepted only for the literal
  safe whitelist `echo ...` (literal words) or literal `exit /b <N>`; any
  other tail (including variable-expanded/compiler tails such as
  `if 1==1 %C% ...` or `if exist test.c %CC% ... @flags.rsp`) is rejected as
  `build-unsupported-construct` rather than expanded or audited. `REM` lines
  are recognized as complete physical lines: a trailing unquoted `^` on a
  `REM` line is not a continuation and is rejected as
  `build-unsupported-construct` by the script-wide caret scan; the next
  physical line is then audited as its own command, matching cmd.exe, so it
  cannot hide a GCC invocation. `::` comment lines follow the same caret
  script-wide scan.

Shell scripts have no caret escape, so inline-caret rejection is batch-only;
brace, response-file, assignment-prefix, IFS, array, if-tail/REM and
all-command-line metacharacter/wrapper rejection apply to shell and batch as
specified. Existing checked-in scripts that rely on now-rejected syntax (for
example a batch `nm ... | findstr ... >nul` pipeline, an inline
`if ... ( ... & ... )` form, or an unquoted array expansion) must be rewritten
to the supported grammar as part of the implementation and remain accepted
along with all other real scripts.

Parity fixtures: all 50 existing build-script fixtures that contain a
compiler invocation (32 shell, 18 batch; none currently carries any `-O*` or
codegen flags) gain `-Os`, `-fno-builtin` and
`-fno-tree-loop-distribute-patterns` so their expected findings do not change.
Add failing fixtures for missing `-Os` on Linux and Windows, wrong optimization
(`-O0`, bare `-O`, `-Ofast` and another `-O*`), duplicate (`-Os -Os`) and
conflicting (`-Os -O2`) optimization flags, failing object-only `-c` and
helper-link invocations, negative fixtures for missing `-fno-builtin`
(`fail-missing-no-builtin-linux`, expecting
`<script>:build-missing-no-builtin`) and missing
`-fno-tree-loop-distribute-patterns`
(`fail-missing-no-tree-loop-distribute-patterns-windows`, expecting
`<script>:build-missing-no-tree-loop-distribute-patterns`), each carrying the
other required flags so only the intended finding is reported, plus four
forbidden-positive-flag fixtures covering both `-fbuiltin` and
`-ftree-loop-distribute-patterns` in both shell and batch forms
(`fail-forbidden-flag-fbuiltin-linux`,
`fail-forbidden-flag-fbuiltin-windows`,
`fail-forbidden-flag-tree-loop-distribute-linux`,
`fail-forbidden-flag-tree-loop-distribute-windows`) with each positive flag
placed alongside the required negative flags and expected
`<script>:build-forbidden-flag`; ensure passing fixtures include all three
required flags and no positive forbidden flag. Add bounded-grammar bypass
fixtures covering batch inline caret escapes and response-file tokens in
shell and batch forms:
`fail-unsupported-caret-fbuiltin-windows` and
`fail-unsupported-caret-tree-loop-windows` (Windows batch scripts spelling
`-f^builtin` or `-ftree-loop-distribute-^patterns` with an unquoted inline
caret, expecting `<script>:build-unsupported-construct`),
`fail-unsupported-response-file-linux` and
`fail-unsupported-response-file-windows` (Linux/Windows scripts passing
`@flags.rsp` to GCC, expecting `<script>:build-unsupported-construct`). Add
shell+batch fixtures for every strict-grammar case:
`fail-multiword-cc-response-shell` and `fail-multiword-cc-response-batch`
(multi-token `CC` plus `@flags.rsp`), `fail-batch-inert-inline-caret`
(`echo hello^world` plus valid gcc), `fail-batch-scalar-quoted-caret`,
`fail-batch-scalar-quote-only` and `fail-batch-scalar-unbalanced-quote`
(quote/caret-bearing `set` values), `fail-batch-continuation-caret-spaces`
(caret followed by spaces) and `fail-batch-quoted-caret-continuation` (quoted
caret literal, next gcc line audited with a forbidden positive flag expecting
`<script>:build-forbidden-flag`), `fail-brace-response-shell` and
`fail-brace-flag-shell` (shell brace expansion), and shell+batch command-line
fixtures `fail-command-single-amp-shell`/`-batch`,
`fail-command-single-pipe-shell`/`-batch`,
`fail-command-redirection-shell`/`-batch`,
`fail-command-parentheses-shell`/`-batch`, `fail-command-double-at-batch`,
`fail-command-wrapper-call-batch` and `fail-command-wrapper-eval-shell`, all
expecting `<script>:build-unsupported-construct`. Add round-04 strict-grammar
shell+batch fixtures: `fail-shell-assign-prefix-direct` (direct `A=1 gcc ...`),
`fail-shell-assign-prefix-var` (`C=gcc` + `A=1 $C ... -fbuiltin`) and
`fail-shell-assign-prefix-response` (`C=gcc` + `CFLAGS=-O2 $C ... @flags.rsp`),
`fail-shell-array-scalar-reassign` (`X=(a b)` then `X=plain`),
`fail-shell-unquoted-array-at` and `fail-shell-unquoted-array-star`
(unquoted `${EXTRA[@]}`/`${EXTRA[*]}` expansions),
`fail-shell-ifs-assignment` (`IFS=,` with comma-split hidden flag),
`fail-batch-if-var-compiler` (`if 1==1 %C% ... -fbuiltin`) and
`fail-batch-if-response` (`if exist test.c %CC% ... @flags.rsp`) expecting
`<script>:build-unsupported-construct`, plus
`fail-batch-rem-caret` (`REM note ^` followed by a gcc line with `-fbuiltin`,
expecting `<script>:build-forbidden-flag` from the now-audited next line and
`<script>:build-unsupported-construct` for the REM caret), and passing pure
allowed cases (existing scripts plus a safe-if tail fixture). Each failing
fixture carries otherwise valid required flags and a valid test source where
needed so only the intended findings are reported. Every case payload
(including all 21 new build-script payloads) MUST use the `.fixture` suffix
(rename build payloads to `build-*.sh.fixture`/`build-*.bat.fixture`); remove
stray markdown backticks from `fail-batch-scalar-quote-only` and
`fail-batch-scalar-quoted-caret` compiler lines so they retain valid batch
syntax. Fixture payloads remain `.fixture` files with pinned bytes; canonical
table remains LF.

### Spec and documentation structure

- `freestanding-runtime`: REMOVE the two baseline requirements
  "Freestanding startup provides compiler-emitted memory intrinsics" and
  "Freestanding runtime regression coverage" with reason and migration
  (OpenSpec requires whole-block scenario preservation for MODIFIED, and the
  old regression scenario exercised the removed wrappers); ADD "Freestanding
  startup defines no memory intrinsics" and "Freestanding runtime regression
  covers clock TLS and thread pool". This capability owns the authoritative
  startup-symbol prohibition and regression-test scope.
- `test-stdlib-cleanup`: MODIFY the canonical rule-table, gate and parity
  requirements for the three keys/findings/fixtures plus the forbidden positive
  flags and `build-forbidden-flag`; ADD "Tests compile at -Os and rewrite
  memory intrinsic emissions" covering `-Os`, `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns` anti-synthesis behavior plus the
  fallback rewrite rule, which cross-references `freestanding-runtime` rather
  than restating the startup no-symbol rule.
- `build-script-hygiene`: MODIFY the freestanding build-script requirement to
  require `-Os`, `-fno-builtin` and `-fno-tree-loop-distribute-patterns` on
  every compiler invocation, reject other optimization flags with
  `build-missing-os`, missing codegen flags with the distinct codegen-flag
  findings, `-fbuiltin`/`-ftree-loop-distribute-patterns` with
  `build-forbidden-flag` in any order, and script-wide bounded-grammar
  violations (batch inline carets, scalar quote/caret values, multi-token
  command words, shell braces, every-line metacharacters/grouping/redirection
  and wrappers) with `build-unsupported-construct`.
- `test-suite-runner`: MODIFY the gate-preflight requirement to include the
  canonical optimization and codegen flag rules, forbidden synthesis flags and
  all strict bounded-grammar rejections, and add preflight scenarios for
  missing/non-canonical optimization flags, missing codegen flags, forbidden
  positive flags and bounded-grammar constructs.

`AGENTS.md` replaces the startup-memory-intrinsics bullet with the no-intrinsics
and `fun_memory_*` rewrite policy, adds `-Os`, `-fno-builtin` and
`-fno-tree-loop-distribute-patterns` to the freestanding test binary policy,
adds the three keys to the single-valued list and `build-missing-os`,
`build-missing-no-builtin` and `build-missing-no-tree-loop-distribute-patterns`
to the gate findings list, adds `-fbuiltin` and
`-ftree-loop-distribute-patterns` to the forbidden-flag description with
`build-forbidden-flag` (including alongside the required negative flags),
records that the codegen flags prevent byte-loop synthesis, and documents the
strict script-wide bounded-grammar rejections as `build-unsupported-construct`:
unquoted inline batch carets (only trailing unquoted caret at end of line is
continuation; quoted caret literal; `REM` caret not continuation/rejected),
batch scalar quote/caret rules and multi-token command words, batch single-line
`if` variable/compiler tails (safe literal `echo`/`exit /b N` and block opener
allowed), shell unquoted brace expansion, shell assignment-prefixed
commands/IFS/array-to-scalar reassignment/unquoted array expansion, every-line
single `&`/`|`, redirection outside heredoc, grouping parentheses outside array
assignment/canonical assignment/inert batch `if` blocks, extra leading `@`, and
wrapper commands (`call`, `eval`, etc.). `README.md`'s stale note claiming all
stdlib functions (`memcpy`, `memset`, etc.) are implemented in `arch/*/` is
corrected to describe the `fun_memory_*` memory primitives and the absence of
startup memory intrinsics, and its build/test guidance documents the same
strict bounded-grammar rejections.

### Verification scope

Per-task verification covers only the suites, gates, parity cases and scripts
touched by that task (startup-object symbol inspection, affected suite
builds/runs, temporary gate fixtures, parity runs, format checks). The full
Linux and Windows matrices, demo runs, both policy gates in parity mode,
format/build-script gates, vendoring into `fundamental-cli` and its smoke tests
are QA gate expectations, not per-task prerequisites.

## Risks / Trade-offs

- **Optimization changes test behavior** → Run every affected suite after
  switching it to `-Os`; QA runs the full matrix on both platforms.
- **Hidden compiler-emitted `mem*` at `-Os` appears as a link failure** →
  Desired early signal; the mandatory `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns` flags prevent byte-loop synthesis, and
  any residual emission triggers rewriting that test source with
  `fun_memory_*` and re-running its suite. The spike found none beyond the
  deliberate `tests/freestanding` wrappers.
- **Optimizer still synthesizes a memory call from a loop form** → Both
  anti-synthesis flags are applied to every compiler invocation including `-c`
  math objects, helper links and library units; QA matrix link failures expose
  any remaining case, fixed in test code by `fun_memory_*` rewrite.
- **A script bypasses anti-synthesis flags with their positive counterparts**
  → `-fbuiltin` and `-ftree-loop-distribute-patterns` are in the canonical
  `build_forbidden_flag` list and rejected with `build-forbidden-flag` anywhere
  in an invocation regardless of order or accompanying negative flags; shell
  and batch parity fixtures cover both positive flags.
- **A script hides positive flags behind batch caret escapes or a GCC response
  file** → Script-wide batch caret validation, strict scalar/multi-token
  command-word rules, shell brace rejection, `@` response-file rejection and
  every-line metacharacter/wrapper validation reject these as
  `build-unsupported-construct` on both gates, with shell+batch parity fixtures
  for every class.
- **Strict grammar collides with existing controlled script forms** → Only the
  explicit supported exceptions remain (shell `&&`/`||`, quoted array expansion
  and assignment, canonical `SCRIPT_DIR`/`PROJECT_ROOT`, confined heredoc;
  batch single leading `@`, trailing unquoted continuation caret on non-`REM`
  lines, inert `if` block opener and literal safe tails). Any existing script
  using rejected syntax is rewritten to supported grammar and all 111 scripts
  are re-verified by both gates and `check-build-scripts.sh`.
- **Parser/state divergence between gates or fixture drift** → Both gates
  reject the same assignment-prefix, IFS, array, `if`-tail, `REM`-caret and
  payload rules; all case payloads carry `.fixture` suffixes with literal valid
  script syntax, and shell+batch parity fixtures lock the verdicts.
- **Canonical table/fixture churn can break parity** → Update both gates,
  canonical table and all 50 compiler-invocation fixtures in the same group,
  then run both gates in parity mode; verify duplicate-key and alternate-table
  behavior for all three new keys on both platforms.
- **Codegen flags change optimization behavior or break a math kernel** → Run
  each affected suite build/run after adding flags; QA runs the full matrix on
  both platforms.
- **Stale startup definitions could linger in a vendored copy** → Re-vendor
  into `../fundamental-cli`, inspect vendored startup sources and run both
  smoke tests; the vendored startup units must contain no memory intrinsics.
- **`-Os` on nonstandard test code might expose undefined behavior that
  `-O0` hid** → Treat failures as test bugs; keep the fix in the test or
  harness rather than lowering optimization.
- **Consumer smoke environment already has unrelated regressions** → Record
  consumer branch/HEAD, vendor result and smoke outcomes in the Pre-push gate
  evidence section; do not modify consumer code in this change.

## Migration Plan

1. Remove the four intrinsic definitions from both startup units and the
   wrapper/tests from `tests/freestanding`, verifying the freestanding
   regression builds and passes on both platforms.
2. Switch the 27 real test build scripts to `-Os` (21 replacing `-O0`, six
   adding it), add `-fno-builtin` and `-fno-tree-loop-distribute-patterns` to
   every compiler invocation of all 106 real scripts (54 Linux, 52 Windows;
   helpers and `-c` math invocations included), leave the five Windows
   placeholders unchanged, and verify each affected suite.
3. Add the three canonical required keys and forbidden positive flags
   `-fbuiltin`/`-ftree-loop-distribute-patterns`, implement
   `build-missing-os`, `build-missing-no-builtin`,
   `build-missing-no-tree-loop-distribute-patterns`,
   `build-forbidden-flag` and strict script-wide bounded-grammar
   `build-unsupported-construct` rejection (batch carets/scalars/continuations,
   `REM` carets, single-line `if` tails and multi-token command words, shell
   assignment prefixes/IFS/arrays/braces, every-line
   metacharacters/grouping/redirection/wrappers and `@` response files) in both
   gates, adjust any checked-in scripts that violate strict grammar, rename new
   build-script payloads to `.fixture` and remove stray fixture backticks,
   update fixtures/manifest (including all shell+batch grammar fixtures) and
   verify parity; update runners' gate expectation documentation, `AGENTS.md`
   and `README.md`.
4. Run the QA matrix, gates, format/hygiene checks, re-vendor and smoke tests,
   and validate/archive the change.
