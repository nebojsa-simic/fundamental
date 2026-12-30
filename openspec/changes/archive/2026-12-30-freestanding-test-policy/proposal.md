# Proposal: freestanding-test-policy

## Why

The test source policy currently exempts test binaries from freestanding
linkage: AGENTS.md says tests remain hosted executables and the policy is
source-level only. That leaves every suite dependent on a C runtime and hides
libc/POSIX seam dependencies, so a library or test change that reaches libc can
only be caught by source inspection. The user directive removes that exemption:
every test executable and helper built from repository test sources must be a
freestanding `-nostdlib -ffreestanding` binary, with `cli_main`, the platform
arch startup unit, and only OS import libraries or raw syscalls.

The explore spike proved this is feasible on both platforms with no permanent
hosted category: 47/50 Windows suites and 57/57 Linux invocations link once the
compiler-emitted memory intrinsics and a small test-only Linux raw-syscall
support unit exist; the 3 remaining Windows suites only need Win32 replacements
for POSIX fixture calls. 4 entry files already define `cli_main`, 58 need
conversion (plus removing the hosted wrapper in `tests/startup/test.c`), and
the non-suite sources are 2 host-only math tools and 1 unreferenced dead test.

## What Changes

- **BREAKING** — Every suite build script compiles with `-ffreestanding` and
  links with `-nostdlib` plus the platform arch startup unit; Windows adds
  `-Wl,--subsystem,console` and only allowed OS import libraries; Linux adds
  `arch/config/linux-amd64/env.c` for startup environment capture and drops
  `-pthread` / all `-l*` libraries. No hosted test binary remains and no hosted
  "pure API suite" exception exists.
- Convert all 58 suite/helper entry sources from hosted `main` to
  `int cli_main(int argc, const char **argv)` (explicit source conversion, no
  macro wrapper); remove the hosted `main` wrapper from `tests/startup/test.c`;
  update config helper prototypes to `const char **`. Delete the unreferenced
  `tests/hashmap/test_custom_types.c`.
- Move the two host-only math tools to `tools/math/generate_golden.c` and
  `tools/math/debug_q8.c` outside `tests/`, updating their relative output and
  include paths for the new location; remove the `exempt_file` policy
  exemption. They remain host-only development tools that no suite builds.
- Normalize every test build script to the policy gate's bounded build-script
  grammar (supported assignments/arrays/expansions, comments/continuations and
  compiler invocations; unsupported constructs rejected).
- Add freestanding memory intrinsics (`memcpy`, `memset`, `memmove`, `memcmp`)
  to the platform arch startup units so compiler-emitted calls resolve without
  libgcc; add the test-only Linux raw-syscall support unit
  `tests/test_sys_linux-amd64.c` for POSIX symbols used by Linux seams; replace
  POSIX file calls in the 3 Windows file-suite seams with Win32 APIs; replace
  the Linux page-size seam's `sysconf` with a raw `/proc/self/auxv` parse and
  the filesystem seam's `environ` with the startup-captured envp.
- Extend the test policy gate (both platform gates and the canonical rule
  table) to reject hosted `main` definitions, require freestanding build-script
  linkage markers, allowed OS import libs and no hosted link flags, and update
  parity fixtures. Runners delete stale candidate outputs before build and add
  a PATH-only post-build binary audit that rejects hosted CRT/runtime imports
  and dynamic linkage with per-tool skip notices (tool absence never fails).
- Update `AGENTS.md` and QA gate guidance: tests are now freestanding; QA
  requires the full matrix, gates, format/build-script checks and vendor smoke
  tests with freestanding entry-point binaries.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `test-stdlib-cleanup`: all suite/helper binaries must be freestanding with
  `cli_main`; seam units must link without hosted libc; host-only math tools
  move outside `tests/`; the source policy gate rejects hosted `main` and
  enforces build-script freestanding linkage; canonical rule table and parity
  fixtures updated.
- `freestanding-runtime`: platform startup objects provide compiler-emitted
  memory intrinsics; Linux startup's `fun_arch_set_envp` dependency is resolved
  by linking `env.c` in every Linux test link; test-only raw-syscall Linux
  support unit supplies the POSIX symbol surface test seams need.
- `build-script-hygiene`: test build scripts must compile with
  `-ffreestanding` and link freestanding with the arch startup unit, allowed
  OS import libraries only, and no hosted runtime flags.
- `test-suite-runner`: gate preflight covers source and build-script rules;
  the runner audits fresh test binaries for hosted linkage before running
  suites when audit tools are available.

## Impact

- `AGENTS.md`: removes the hosted-test exemption and documents the freestanding
  policy, build flags, raw-syscall support unit, host-only tools path and QA
  expectations.
- `arch/startup/windows-amd64/windows.c`,
  `arch/startup/linux-amd64/linux.c`: memory intrinsics added alongside the
  existing startup/stack-probe code.
- `tests/`: 58 entry sources converted, `tests/startup/test.c` wrapper removed,
  `tests/hashmap/test_custom_types.c` deleted, Linux/Windows seam updates,
  new `tests/test_sys_linux-amd64.c`, ~106 suite build scripts updated (52 real
  Windows + 54 Linux including math variants; 5 Windows no-op placeholders
  unchanged), host-only math tools moved out to `tools/math/`.
- Repository gates: `check-test-stdlib.sh`, `check-test-stdlib.ps1`,
  `scripts/test-stdlib-policy.txt` and parity fixture corpus; runners
  `run-tests-linux-amd64.sh` / `run-tests-windows-amd64.ps1` binary audit.
- No public library API or behavior change; demos already freestanding and
  unaffected except that startup memory intrinsics resolve automatically.
