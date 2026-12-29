# Proposal: finish-test-stdlib-cleanup

## Why

The earlier test-stdlib cleanup left suite-built test sources still including
C stdlib headers, shared test sources with OS headers and platform `#ifdef`s,
and no automated way to stop regressions. That makes the test tree depend on a
runtime environment the library itself does not assume, and leaves TLS tests
hand-rolling hex decoding with `sscanf()` because the string module has no hex
decoder. An obsolete standalone thread-pool race diagnostic and its build
scripts also remain in the test tree.

The current baseline has 122 tracked `.c`/`.h` files under `tests/`; excluding
the two host-only math tools leaves 120 scanned files, of which 41 directly
include a banned C stdlib header (26 shared, 15 seam), plus shared `<errno.h>`
and OS/arch headers, four shared sources with `_WIN32` conditionals,
call-only `assert(` uses in `file_notification` and `file_overflow`, and an
arch include reached through `-I` in `file_overflow`.

## What Changes

- Remove all C stdlib headers, calls, macros and objects from suite-built test
  sources (shared sources and platform seams), replacing them with library
  primitives.
- Keep shared test sources platform-neutral: they may include fundamental
  library headers, repository-local test helper headers and library-internal
  project headers under `src/`, plus `<stdint.h>`, `<stddef.h>` and
  `<stdbool.h>`; OS/arch headers and platform conditional compilation are
  forbidden. Inherently OS-specific cases move behind per-platform seam units
  whose native OS APIs are limited to operations with no library primitive
  (ACL/ownership/permissions, symlink/FIFO creation, file deletion such as
  `unlink`/`DeleteFileA`, unexposed stat metadata, error mapping, page size,
  the raw socket/thread test peer, and OS thread/sleep scaffolding) plus
  inherently OS-specific test scaffolding the library does not provide (env,
  process, cwd, temp names, rename/move including seam-only POSIX
  `rename`/`renameat`, named pipes); implemented
  semantically matching library primitives (`fun_filesystem_create_directory`/
  `remove_directory`/`list_directory`, `fun_file_size`, `fun_file_exists`,
  file read/write and walk) are used where they exist, while
  `fun_filesystem_create_file` is not mandated (no Linux backend; Windows
  truncates). The banned C stdlib helper set remains unconditionally rejected
  in seams.
- Exempt the two host-only math tools (`tests/math/tools/generate_golden.c` and
  `tests/math/debug_q8.c`) from the policy; they stay out of suites and out of
  the gate's scan.
- Delete `tests/thread-pool/reproduce_race.c` and its two
  `build-reproduce-*` scripts.
- Add public `fun_string_from_hex(String hex, uint8_t *output, size_t
  output_size)` to the string module, with unit tests in
  `tests/stringConversion`, and use it for the TLS test's `unhex()` helper.
- Add one canonical rule table (`scripts/test-stdlib-policy.txt`, LF pinned)
  and a checked-in parity fixture corpus (`scripts/test-stdlib-policy-cases/`)
  whose payload files use a non-`.c`/`.h` `.fixture` suffix (outside the format
  gate, bytes pinned in `.gitattributes`) and materialize per-case mini-trees as
  scan roots; both POSIX and Windows policy gates consume the same table and
  fixture manifest, scan only suite-built test sources via an ignore-independent
  worktree walk, and are wired into the Linux and Windows test runners before
  the suite phase.
- Document the policy, gate, seam rules and exemptions in `AGENTS.md`.

No full `-nostdlib` linkage is introduced for test binaries; the policy is
source-level only.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `test-stdlib-cleanup`: expands the existing test source policy to the full
  banned-header set (`ctype.h` and `time.h` included), defines the clarified
  shared allow-list, platform-seam rules and host-only exemptions, and adds
  the canonical policy gate, its include/call rules and parity fixtures.
- `string`: adds the `fun_string_from_hex` hex-decoding operation.
- `test-suite-runner`: both platform runners run the test-source policy gate
  before compiling or running suites and skip all suite builds cleanly on a
  gate failure.

## Impact

- `include/fundamental/string/string.h`, `src/string/stringConversion.c`: new
  public API and implementation; no new source unit or build-script source-list
  changes (TLS build scripts already link `stringConversion.c`).
- `tests/stringConversion`: unit coverage for `fun_string_from_hex`.
- `tests/` suite-built `.c`/`.h` sources, including shared helpers/fixtures and
  per-platform seam units; platform-specific code extracted into seam units.
- `tests/tls/test_tls.c`: `unhex()` becomes a thin call to
  `fun_string_from_hex`; C stdlib usage removed.
- `tests/thread-pool/reproduce_race.c` and `build-reproduce-linux-amd64.sh` /
  `build-reproduce-windows-amd64.bat` deleted.
- Repository policy gate scripts (`check-test-stdlib.sh`,
  `check-test-stdlib.ps1`), canonical rule table
  `scripts/test-stdlib-policy.txt` and parity fixture corpus
  `scripts/test-stdlib-policy-cases/` at the repository root; invoked by
  `run-tests-linux-amd64.sh` and `run-tests-windows-amd64.ps1`.
- `.gitattributes`: pin the parity fixture corpus bytes (`-text`) and the
  canonical rule table (`text eol=lf`) so CRLF/continuation fixtures and rule
  data survive checkout unchanged; `.fixture` files are not selected by the
  `*.c`/`*.h` format gate.
- `AGENTS.md`: test source policy, seam rules, exemptions and gate commands.
