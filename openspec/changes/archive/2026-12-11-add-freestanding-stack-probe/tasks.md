# Tasks

## 1. Windows stack-probe helper

- [x] 1.1 Add a file-scope `__asm__` block defining `___chkstk_ms` to
  `arch/startup/windows-amd64/windows.c`, preserving `RAX` and probing each
  4 KiB page; verify `objdump -d` shows the symbol in an object compiled from
  that file.

## 2. Freestanding regression test

- [x] 2.1 Add `tests/stackprobe/test.c` with a `noinline` function whose
  volatile frame exceeds 4 KiB and a `cli_main` entry that reports failure;
  verify it compiles freestanding on both platforms.
- [x] 2.2 Add `tests/stackprobe/build-windows-amd64.bat` without
  `-mno-stack-arg-probe`; verify `test.exe` links with no undefined
  `___chkstk_ms` and exits 0, and the build script fails if `nm` does not
  report the helper.
- [x] 2.3 Add `tests/stackprobe/build-linux-amd64.sh`; verify `test` builds and
  exits 0.
- [x] 2.4 Add the Windows-only ABI unit (`test_stack_probe_abi_windows.c`,
  enabled by `-DFUNDAMENTAL_TEST_STACK_PROBE_ABI`) that calls the helper with
  boundary sizes and checks `RAX`/`RCX`/`RBX` preservation; verify
  `stack_probe_helper_abi` passes.

## 3. Enable probing and document it

- [x] 3.1 Remove `-mno-stack-arg-probe` from the README zero-stdlib instructions
  and the 16 freestanding demo Windows build scripts (including
  `demos/gpt-demo/tools/`); verify `grep` finds no remaining occurrences, all
  16 updated scripts build, and `demos/trace` runs.
- [x] 3.2 Document that the Windows startup object must be part of the
  freestanding link and that `cli_main` (not `main`) is the entry; verify the
  exact README command links and runs a program with a multi-page frame.

## 4. Full verification

- [x] 4.1 Run `run-tests-windows-amd64.bat` and verify every suite passes,
  including `tests/stackprobe` (full-suite log scanned for `FAIL:`,
  `undefined reference`, and `error:`; no hits).
- [x] 4.2 Run `run-tests-linux-amd64.sh` (via WSL fedora) and verify
  `tests/stackprobe` passes. The Linux suite has 21 pre-existing failures at
  HEAD (missing console/string objects in old `.sh` scripts) unrelated to this
  change; none are in `tests/stackprobe`.

## Workflow follow-up

- Vendor into `fundamental-cli`, run its smoke tests, and archive this change.
- Separately, repair the 21 stale Linux test build scripts (pre-existing at
  HEAD; not part of this change).