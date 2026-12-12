# Tasks

## 1. Fix the Fallback Buffer

- [x] 1.1 In `arch/config/linux-amd64/env.c`, add a file-scope
  `#define ENV_FALLBACK_CAPACITY 65536` with a comment stating that the
  buffer is one byte larger because `fun_platform_read_text_file()`
  writes a terminator after the bytes it read; change the fallback to
  `char env_buf[ENV_FALLBACK_CAPACITY + 1]` and pass
  `sizeof(env_buf) - 1` as the read limit; add a comment at the call site
  naming the `max_size + 1` contract. Do not add a post-read
  `bytes_read` guard: the terminator is written inside the helper before
  it returns, so such a check cannot prevent the write. Verify with
  `tests/config/build-linux-amd64.sh` in WSL Fedora that the unit
  compiles with `-Wall -Wextra`.
- [x] 1.2 Document the `max_size + 1` buffer contract on the
  `fun_platform_read_text_file()` prototype comment in
  `src/config/config.c` (it currently only says "Null-terminates result")
  and on the Linux implementation comment, so the next caller reads the
  requirement where they add the call.

## 2. Regression Test

- [x] 2.1 Add `tests/config/env_fallback_test.h` declaring
  `void fun_test_env_fallback_run(int argc, char **argv, int *passed, int *failed);`
  with a comment explaining the platform-unit split and that the child
  lines are advisory. Change `tests/config/test_config.c`'s `main` to
  `int main(int argc, char **argv)`, include the header, and call the hook
  once before the regular suite so its (parent-side) results are included
  in the "N passed, M failed" summary. No platform guards in the shared
  file.
- [x] 2.2 Add `tests/config/test_env_fallback_linux-amd64.c` (it needs
  `extern` declarations for `fun_arch_set_envp()` and
  `fun_platform_env_lookup()`, which no public header exposes — the same
  pattern `test_config.c` already uses for `fun_arch_set_envp`):
  - Local `#define FALLBACK_CAPACITY 65536u` documented as mirroring
    `ENV_FALLBACK_CAPACITY`, and block builders shared by parent and
    child that lay entries out contiguously in one buffer. A
    name-crossing entry and a value-crossing entry cannot share a block
    (whichever crosses first forces every later entry past the read
    limit), so two big blocks are built:
    - Straddling-name block, in this order: `FUN_ENV_FALLBACK_FIRST=first-ok`
      at offset 0; a `FUN_ENV_FALLBACK_PAD1=` filler sized so
      `FUN_ENV_FALLBACK_INSIDE=inside-ok` follows it and ends with its NUL
      at offset `FALLBACK_CAPACITY - 11`; the straddling entry, whose
      ~195-byte name starts 10 bytes before the cap and whose `=` is past
      it; a ~70 KiB `FUN_ENV_FALLBACK_PAD2=` entry; and
      `FUN_ENV_FALLBACK_TAIL=tail-ok` entirely past the cap. Parent
      asserts block size > 64 KiB, the straddle offset ==
      `FALLBACK_CAPACITY - 10`, and INSIDE's NUL offset ==
      `FALLBACK_CAPACITY - 11`.
    - Straddling-value block, in this order: `FUN_ENV_FALLBACK_FIRST=first-ok`
      at offset 0; a `FUN_ENV_FALLBACK_PAD3=` filler sized so
      `FUN_ENV_FALLBACK_CUT=` starts 50 bytes before the cap with a
      200-byte value that continues past it, followed by a
      `FUN_ENV_FALLBACK_CUT_TAIL=cut-tail-ok` entry entirely past the cap.
      Parent asserts the CUT offset == `FALLBACK_CAPACITY - 50`.
    - Both big blocks end with an `ASAN_OPTIONS=detect_leaks=0` entry so
      inherited children stay under the same sanitizer options; it is
      appended after `TAIL`/`CUT_TAIL` (past the cap), so it cannot move
      any asserted offset.
  - Self path via `readlink("/proc/self/exe")`, falling back to `argv[0]`.
  - Parent runs three children with `fork()` + `execve()`: `--child-big`
    (straddling-name block), `--child-cut` (straddling-value block), and
    `--child-small` (exactly `FUN_ENV_FALLBACK_FIRST=first-ok`);
    `waitpid()` and report exactly one counted check per child, folding
    each block's layout assertions into that child's result and failing on
    non-zero exit (including 127 from a failed `execve`) or a signal.
  - Big child: `fun_arch_set_envp(NULL)`, then assert FIRST resolves to
    `first-ok`, INSIDE resolves to `inside-ok`, TAIL is `-1`, the
    straddling name is `-1`, and an absent name is `-1`. Cut child:
    `fun_arch_set_envp(NULL)` with a 256-byte `out_buf`, then assert the
    CUT variable returns exactly the 29-character value prefix (a larger
    cap yields a longer prefix and a smaller one a shorter prefix or `-1`,
    so either drift fails) and that `FUN_ENV_FALLBACK_CUT_TAIL` is `-1`.
    Small child: `fun_arch_set_envp(NULL)`, FIRST resolves to `first-ok`,
    an absent name is `-1`. All children print one advisory `✓`/`FAIL:`
    line per check, `fun_console_flush()`, and `_exit(failures ? 1 : 0)`
    so they never re-enter the suite.
- [x] 2.3 Add `tests/config/test_env_fallback_windows-amd64.c`
  implementing the hook (with the same `extern` declarations for
  `fun_arch_set_envp()` and `fun_platform_env_lookup()`): with
  `fun_arch_set_envp(NULL)`, resolve a
  ~1000-byte value set with `SetEnvironmentVariableA()`, assert it
  round-trips byte for byte, assert an absent name reports `-1`, and
  remove the variable afterwards with
  `SetEnvironmentVariableA(name, NULL)`; cast `argc`/`argv` to `(void)`.
  Document in the file that Windows has no fixed block or read helper
  (so no 64 KiB trigger) and that the `buf_size`-too-small divergence is
  a known deviation recorded in the spec, not tested here.
- [x] 2.4 Update the build scripts: `build-windows-amd64.bat` compiles
  `test_env_fallback_windows-amd64.c`; `build-linux-amd64.sh` compiles
  `test_env_fallback_linux-amd64.c`, appends `$CFLAGS_EXTRA` to `CFLAGS`
  and `$LDFLAGS_EXTRA` to the link line for the whole unit (all sources,
  so `env.c` is instrumented), and, when `CFLAGS_EXTRA` contains
  `-fsanitize=address`, fails unless `nm` on the built binary shows
  `__asan_report_store1` (proof that a source was instrumented, not just
  that the runtime was linked), and rejects sanitizer flags supplied only
  through `LDFLAGS_EXTRA`. Verify both scripts build cleanly on their
  platforms.

## 3. Verification

- [x] 3.1 Pre-fix ASan proof (single procedure, in place): with the
  task-1 fix applied, copy `arch/config/linux-amd64/env.c` to
  `/tmp/env_fixed.c`, restore the pre-fix lines in place (exactly
  `char env_buf[65536];` plus `sizeof(env_buf)` as the limit, macro and
  derived limit removed), run
  `CFLAGS_EXTRA=-fsanitize=address LDFLAGS_EXTRA=-fsanitize=address bash tests/config/build-linux-amd64.sh`
  inside `podman run --rm -v <repo>:/w -w /w docker.io/library/gcc:14`,
  then run the binary with `ASAN_OPTIONS=detect_leaks=0`; confirm the
  `stack-buffer-overflow` report names the terminator store in
  `fun_platform_read_text_file()` reached from
  `fun_platform_env_lookup()` and that the build-script instrumentation
  check passed (so the flags reached `env.c`). Restore the fixed file
  from `/tmp/env_fixed.c`, confirm `git diff` still shows only the
  intended change, and record the command plus report header in
  design.md's spike findings.
- [x] 3.2 Post-fix ASan gate: with the fix restored, the same build and
  environment must exit 0 with no sanitizer output, including the
  big-block, cut-block, and small-block children. Observed: the build
  reports `NOTE: run with ASAN_OPTIONS=detect_leaks=0`, there are zero
  `AddressSanitizer` lines, and all three `test_env_fallback_*` checks
  pass; the only failure is the pre-existing container-filesystem
  `test_config_set_ini_write_failure`. Re-running 3.1 against the updated
  gate still reproduces the pre-fix `stack-buffer-overflow` from
  `child_big`/`child_cut`, and an `LDFLAGS_EXTRA`-only ASan request is
  rejected with an explicit error.
- [x] 3.3 Run `tests/config/build-windows-amd64.bat` then `test.exe` on
  Windows and `tests/config/build-linux-amd64.sh` then `./test` in WSL
  Fedora; both suites must pass and the summary must include the new
  parent-side checks.
- [x] 3.4 Run the full suites (`run-tests-windows-amd64.bat`,
  `run-tests-linux-amd64.sh` in WSL Fedora) and record pre-existing
  failures unrelated to this change, comparing with `main` when in doubt.
  Observed: Windows runner reports "All tests completed successfully".
  The Linux runner stops at `tests/collections` (its build script omits
  the console sources — pre-existing link failure on `main`). A
  per-directory sweep of a CRLF-normalized tree passes 27 and fails 20;
  the same 20 directories fail identically on an untouched `main` archive
  (including `tests/config`, whose single failure is
  `test_config_set_ini_write_failure` on that filesystem), so none are
  caused by this change.

## 4. Pre-Push and Validation

- [x] 4.1 Update `README.md`'s config bullet (line ~393) from "Linux
  (`getenv`/`readlink`)" to the actual sources — captured startup `envp`
  or `/proc/self/environ`, and `readlink` — matching the corrected spec
  scenario.
- [x] 4.2 Vendor into `../fundamental-cli` on both platforms, remove any
  stale vendored files left behind by `xcopy`/`cp`, then run
  `smoke-test-windows-amd64.bat` and `./smoke-test-linux-amd64.sh`; both
  must pass before pushing.
  Observed: the Windows smoke test passes (19 passed, 0 failed). The
  vendored `arch`, `src` and `include` trees are byte-identical to the
  repository (verified by hashing), with no extra files. The Linux smoke
  test cannot run: `fundamental-cli`'s committed `build-linux-amd64.sh`
  references a `src/cli.c` that does not exist in that repository (HEAD
  has `src/cli/cli.c`) and its `fun` build command is truncated to a
  source-list fragment, so it fails before reaching any vendored source.
  Pre-existing and unrelated to this change; the same vendored sources
  compile and pass on Linux via `tests/config` (see 3.3).
- [x] 4.3 Run `openspec validate fix-config-env-fallback-overflow` and
  confirm the change is archive-ready.