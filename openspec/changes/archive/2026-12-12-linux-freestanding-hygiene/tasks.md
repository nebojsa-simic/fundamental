# Tasks

## 1. Repository build-script policy

- [x] 1.1 Add root `.gitattributes` with `*.sh text eol=lf` and
  `*.bat text eol=crlf`, and delete `demos/pem-inspect/.gitattributes` (its
  only rule is now covered; keep `demos/ini-config/.gitattributes` because it
  also pins `ini-config.ini`). Verify with
  `git check-attr text eol -- demos/trace/build-linux-amd64.sh demos/trace/build-windows-amd64.bat`,
  which must report `text: set` and the matching `eol` for each file
- [x] 1.2 Renormalize and re-check out so existing worktrees match the policy:
  `git add --renormalize .`, commit, then `git rm --cached -r .` followed by
  `git reset --hard`. Verify `git ls-files --eol '*.sh'` reports only
  `i/lf`/`w/lf` and `git ls-files --eol '*.bat'` reports `i/lf` with `w/crlf`
- [x] 1.3 Prove the CRLF breakage is gone: run
  `head -1 demos/gpt-demo/build-linux-amd64.sh | od -c` in WSL and verify the
  `#!/bin/bash` line ends with `\n` and no `\r`, then run
  `bash -n demos/gpt-demo/build-linux-amd64.sh` and
  `bash -n demos/gpt-demo/build-linux-amd64-avx2.sh` under WSL and verify both
  parse with no `$'\r'` errors
- [x] 1.4 Set the executable bit on every tracked shell script
  (`git update-index --chmod=+x` for each entry that is not `100755`),
  including `demos/validate-demo.sh`, `demos/gpt-demo/build-linux-amd64-*.sh`
  and `tests/math/build-linux-amd64-*.sh`. Verify
  `git ls-files -s '*.sh' | grep -v '^100755'` prints nothing
- [x] 1.5 Replace the ad-hoc demo entries in `.gitignore` with one documented,
  `demos/`-scoped block covering every demo artifact (`demos/*/demo`,
  `demos/*/demo.exe`, `demos/*/bignumber-calc`, `demos/*/bignumber-calc.exe`,
  `demos/*/github-fetch`, `demos/*/github-fetch.exe`, `demos/*/pem-inspect`,
  `demos/*/pem-inspect.exe`, `demos/*/gzip-decompress.exe`,
  `demos/*/untar.exe`, `demos/*/gguf-probe.exe`, `demos/*/meta-probe.exe`,
  `demos/*/tools/inspect_gguf.exe`), and delete the redundant
  `demos/gpt-demo/.gitignore`. Verify `git check-ignore -v` matches
  `demos/github-fetch/github-fetch` and `demos/bignumber-calc/bignumber-calc`
  with the new block's line number (not a later generic rule), matches
  `demos/pem-inspect/pem-inspect` and `demos/gpt-demo/tools/inspect_gguf.exe`,
  and that `git status --short` stays clean
- [x] 1.6 Repair `tests/thread-pool/build-linux-amd64.sh`: it compiles `test.c`
  (which reports through the console module) without the console and string
  sources, so its link fails with `undefined reference to fun_console_write_line`
  on Linux. Add `src/console/console.c`, `arch/console/linux-amd64/console.c`,
  `src/string/stringConversion.c`, `src/string/stringOperations.c` and
  `src/string/stringTemplate.c`. Verify
  `wsl -e bash -c 'cd tests/thread-pool && bash ./build-linux-amd64.sh && ./test; echo EXIT=$?'`
  prints `All thread-pool tests passed.` and `EXIT=0`
- [x] 1.7 Repair the 18 other Linux test scripts whose source list omits the
  console module their test reports through: `collections`, `fileAppend`,
  `file_concurrent`, `file_durability`, `json`, `memory`, `network-server`,
  `object-pool`, `platform`, `rbtree`, `set`, `stream`, `stringConversion`,
  `stringOperations`, `stringSubstring`, `stringTemplate`, `sync`, `tsv`
  (add `src/console/console.c`, `arch/console/linux-amd64/console.c` and any
  missing `src/string/*.c` unit). Verify every Linux test script compiles by
  looping over `tests/*/build-linux-amd64.sh` and confirming no
  `undefined reference` and no `Compilation failed`
- [x] 1.8 Repair the test bugs that only appear once 1.6/1.7 let those tests
  run: in `tests/fileAppend/test.c`, `tests/file_durability/test.c` and
  `tests/stream/testFileStreamWrite.c` replace stack read buffers with
  `fun_memory_allocate` results (the read API requires library-allocated
  memory) and seed `test_append_existing.txt` instead of relying on an
  ignored fixture; make `tests/file_permission/test.c` skip its
  permission assertions when `access(..., R_OK/W_OK)` shows the filesystem
  ignores mode bits. Verify Linux and Windows both print every check green and
  exit 0, and that re-running the Linux tests in the same directory is
  idempotent

## 2. Freestanding Linux clock

- [x] 2.1 Rewrite `arch/timing/linux-amd64/timing.c` to read
  `CLOCK_MONOTONIC`/`CLOCK_REALTIME` through syscall 228 with a local
  `struct timespec`, returning 0 from both functions when the syscall fails;
  follow the syscall/asm shape of `arch/async/linux-amd64/async.c`. Verify
  `wsl -e bash -c 'gcc -c --std=c17 -Os -ffreestanding -Wall -Wextra -I include arch/timing/linux-amd64/timing.c -o /tmp/timing.o && nm -u /tmp/timing.o'`
  reports no `clock_gettime` and no warnings
- [x] 2.2 Verify hosted consumers still build and run: in WSL,
  `cd tests/trace && bash ./build-linux-amd64.sh && ./test` completes with
  exit 0, and `tests/crypto` still builds (it uses the clock for benchmarks)

## 3. Freestanding thread-local storage

- [x] 3.1 Add the block contract to `include/fundamental/arch/tls.h`: a
  `FUN_TLS_BLOCK_SIZE` (64 bytes) constant documented as "slot 0 at `%fs:0`
  holds the `uint64_t`; freestanding Linux blocks are owned by the arch
  layer". Verify hosted builds still compile via the `tests/trace` build from
  task 2.2
- [x] 3.2 Split `arch/tls/linux-amd64/tls.c` on `__STDC_HOSTED__`: hosted
  keeps `__thread`, freestanding loads/stores `%fs:0` with inline asm and no
  compiler TLS. Verify
  `wsl -e bash -c 'gcc -c --std=c17 -Os -ffreestanding -I include arch/tls/linux-amd64/tls.c -o /tmp/tls.o && objdump -h /tmp/tls.o'`
  shows no `.tbss`/`.tdata` section, while the same command without
  `-ffreestanding` still does
- [x] 3.3 Install the main thread's block in
  `arch/startup/linux-amd64/linux.c` with
  `arch_prctl(ARCH_SET_FS, &static_block)` before `cli_main`, using a static
  zeroed `.bss` block sized from `FUN_TLS_BLOCK_SIZE`. Verify
  `wsl -e bash -c 'gcc -c --std=c17 -Os -nostdlib -ffreestanding -I include arch/startup/linux-amd64/linux.c -o /tmp/startup.o && objdump -d /tmp/startup.o'`
  shows the `arch_prctl` call (syscall number 158, `$0x9e`) in `_start_c`
  before the `cli_main` call, and the process still exits through syscall 60.
  This disassembly check is structural only - task 6.1 is the behavioral
  acceptance gate
- [x] 3.4 Give each pool thread its own block in
  `arch/thread_pool/linux-amd64/thread_pool.c`: when `__STDC_HOSTED__` is 0,
  allocate `FUN_TLS_BLOCK_SIZE` from the memory module, add `CLONE_SETTLS` to
  the clone flags, pass the block as the `tls` argument, and free it in the
  join path and every error path; when `__STDC_HOSTED__` is 1 keep today's
  behavior exactly (no block, no `CLONE_SETTLS`, `tls` argument 0). Verify the
  clone flags expression includes `CLONE_SETTLS` under the freestanding branch
  (`grep -n 'CLONE_SETTLS' arch/thread_pool/linux-amd64/thread_pool.c` shows
  the flag in the `flags` expression, not only a `#define`), that
  `wsl -e bash -c 'cd demos/trace && bash ./build-linux-amd64.sh && timeout 30 ./demo; echo EXIT=$?'`
  prints the span table and `EXIT=0`, and that the hosted suites still pass:
  `tests/thread-pool` and `tests/compute` build and run green under WSL;
  task 6.1 is the behavioral acceptance gate for the freestanding path

## 4. Freestanding file and GGUF backends

- [x] 4.1 Guard the page-size query in `arch/file/linux-amd64/page_size.h`:
  move `#include <unistd.h>` and the `sysconf(_SC_PAGESIZE)` call inside a
  `__STDC_HOSTED__` block, and return 4096 otherwise (the value
  `arch/memory/linux-amd64/memory.c` already assumes). Verify
  `wsl -e bash -c 'gcc -E --std=c17 -Os -ffreestanding -I include arch/file/linux-amd64/fileReadMmap.c | grep -c "sysconf"'`
  prints `0`, and that the hosted `tests/fileRead` build still links
- [x] 4.2 Rewrite `arch/gguf/linux-amd64/mmap.c` with raw
  `open`/`fstat`/`mmap`/`munmap`/`close` syscalls and the local `struct stat`
  layout already used by `arch/file/linux-amd64/fileAppend.c`; include
  `<stdint.h>` properly. Verify
  `wsl -e bash -c 'gcc -c --std=c17 -Os -ffreestanding -Wall -Wextra -I include arch/gguf/linux-amd64/mmap.c -o /tmp/mmap.o && nm -u /tmp/mmap.o'`
  lists no `open`, `fstat`, `mmap`, `munmap` or `close`
- [x] 4.3 Make close release the mapping: change the internal contract to
  `_gguf_platform_close(void *data, uint64_t mapped_size, void *handles[2])`,
  pass `GGufFile.mapped_size` at all three call sites in `src/gguf/gguf.c`,
  update the Windows unit to ignore the new parameter, and encode the Linux
  descriptor as `fd + 1` so descriptor 0 is a valid handle. Verify
  `grep -rn '_gguf_platform_close' src arch` shows every declaration,
  definition and call site with three arguments; the mapping-release behavior
  itself is verified by task 4.4
- [x] 4.4 Extend the existing `tests/gguf/` directory: add
  `tests/gguf/test_gguf_close_linux.c` (self-contained, no model fixture) and
  `tests/gguf/build-linux-amd64.sh` producing `test`. The test writes a
  24-byte GGUF header to a fixed `/tmp` path with raw open/write/close
  syscalls, opens it with `fun_gguf_open`, asserts by reading
  `/proc/self/maps` with raw syscalls that the path is mapped, closes it, and
  asserts the path is gone. State in both scripts' headers that this directory
  builds the model-dependent suite on Windows and the model-free close suite on
  Linux. Verify in WSL with
  `cd tests/gguf && bash ./build-linux-amd64.sh && ./test; echo EXIT=$?` and
  confirm it prints a `✓` line for all four checks and exits 0; temporarily
  reintroducing a `munmap(..., 0)` call MUST make the second check fail
- [x] 4.5 Validate the read range against the file size in
  `arch/file/linux-amd64/fileReadMmap.c` (`fstat`) and
  `arch/file/windows-amd64/fileReadMmap.c` (`GetFileSizeEx`), returning
  `ASYNC_ERROR` with `ERROR_CODE_INDEX_OUT_OF_BOUNDS` when `offset +
  bytes_to_read` exceeds the file. Add "buffer larger than file" and "offset
  past EOF" cases to `tests/fileRead/test_linux.c` and register them in its
  `main`. Verify Linux `tests/fileRead` passes with both new checks, Windows
  `tests/fileRead` still passes its existing past-EOF cases, and
  `tests/file_permission` no longer crashes in the repository directory

## 5. Demo verification

- [x] 5.1 Build and run `demos/trace` freestanding in WSL:
  `cd demos/trace && bash ./build-linux-amd64.sh && timeout 30 ./demo; echo EXIT=$?`
  must print `workers=4 requests=16`, a `Span` table with `total` and
  `request` rows, and `EXIT=0`; then delete the generated `demo` and verify
  `git status --short` reports no untracked files
- [x] 5.2 Build and run `demos/gpt-demo` freestanding in WSL:
  `cd demos/gpt-demo && bash ./build-linux-amd64.sh` must print
  `Build complete: demo` with no `undefined reference`; then
  `timeout 20 ./demo` with **no arguments** must print the `Usage:` banner and
  exit with the demo's usage status (`main.c` returns 1), and
  `timeout 20 ./demo "hi" --prompt-file /nonexistent.txt` must print its
  prompt-file error and exit non-zero; delete `demo` and the object files the
  build created, and verify `git status --short` reports no untracked files.
  The gpt-demo "Missing model file" scenario stays untested here because the
  model path is hard-coded and the 20 B fixture is not in the repository
- [x] 5.3 Verify the demos still build on Windows:
  `demos\trace\build-windows-amd64.bat` and
  `demos\gpt-demo\build-windows-amd64.bat` both exit 0; remove the `demo.exe`,
  `model.o` and `vector_*.o` artifacts they generate and verify
  `git status --short` reports no untracked files

## 6. Regression test and documentation

- [x] 6.1 Add `tests/freestanding/test.c` with
  `tests/freestanding/build-linux-amd64.sh` and
  `tests/freestanding/build-windows-amd64.bat`, all three built with
  `-nostdlib -ffreestanding` and the library startup unit. Take the source
  list from `demos/trace/build-linux-amd64.sh` / `build-windows-amd64.bat`
  (startup, config env, console, memory, string conversion/operations/
  template, timing, tls, thread_pool src+arch, sync) rather than from
  `tests/stackprobe`, which has neither threads nor timing. The test asserts
  sane `fun_timing_now_unix`, nonzero monotonic `fun_timing_now_ns`, clock
  advance during a busy wait, TLS starting at zero, set/get roundtrip, worker
  isolation from the main thread's slot, and the main thread's value surviving
  pool activity, printing one `✓ <name>` line per check. Verify both platform
  builds green: in WSL
  `cd tests/freestanding && bash ./build-linux-amd64.sh && ./test; echo EXIT=$?`
  and on Windows `cd tests\freestanding` then `build-windows-amd64.bat` and
  `test.exe`, each printing seven `✓` lines and exiting 0. This task is the
  behavioral acceptance gate for tasks 3.3 and 3.4 - their grep/disassembly
  checks are structural only
- [x] 6.2 Document the freestanding invariants in the root `AGENTS.md` under
  `## Module Notes`: the arch layer owns `%fs` in freestanding Linux builds,
  freestanding binaries must link `arch/startup/linux-amd64/linux.c` and give
  pool threads their own TLS block, the timing unit uses raw syscalls, and
  freestanding file units assume a 4 KiB page. Verify every file path named in
  the new note resolves: extract them with
  `sed -n '/## Module Notes/,$p' AGENTS.md | grep -oE '[A-Za-z0-9_/.-]+/[A-Za-z0-9_.-]+\.(c|h)'`
  and confirm each path exists from the repository root or under `include/`
- [x] 6.3 Add `demos/AGENTS.md` with demo-scoped rules and the command that
  verifies each: keep `-nostdlib`/`-ffreestanding` in `trace` and `gpt-demo`,
  no libc calls in arch units those demos link, TLS only through `arch/tls`
  (freestanding `%fs` ownership), clock through the syscall, no `sysconf` for
  page size, build scripts LF + executable (no per-directory
  `.gitattributes`), new demo outputs added to the `.gitignore` block, run
  `validate-demo` first, remove generated binaries after verification, and a
  note that a nested `AGENTS.md` is only re-read in a new session. Verify every
  command and path in the file executes or resolves as written (run the
  `git ls-files --eol '*.sh'` and `git ls-files -s '*.sh'` checks it cites from
  the repository root)

## 7. Integration validation

- [x] 7.1 Run the full Linux suite in WSL (`./run-tests-linux-amd64.sh`) and
  verify it ends with `All tests completed successfully` and exit 0, including
  the new `tests/freestanding` entry
- [x] 7.2 Run the full Windows suite (`run-tests-windows-amd64.bat`) and verify
  every test binary exits 0, including `tests\freestanding`
- [x] 7.3 Verify the repository policy end state: `git ls-files --eol '*.sh'`
  shows only `i/lf`/`w/lf`, `git ls-files --eol '*.bat'` shows only
  `i/lf`/`w/crlf`, `git ls-files -s '*.sh'` shows only `100755`, and
  `git status --short` reports no build artifacts; run
  `openspec validate linux-freestanding-hygiene --strict` and verify it is
  valid

## Workflow follow-up

- Run the `AGENTS.md` pre-push gate: vendor into `../fundamental-cli`
  (`./vendor-fundamental.sh` on Linux/Git Bash) and run **both**
  `smoke-test-windows-amd64.bat` and `./smoke-test-linux-amd64.sh`, recording
  both results.
- Archive the change with `openspec archive` after review, QA and security
  review are green.
- Commit and push the change, reporting the commit hash and push result.