# Proposal

## Why

GitHub issue #19
(https://github.com/nebojsa-simic/fundamental/issues/19): running the
Linux demo/test build scripts from a Windows checkout exposed three
pre-existing hygiene defects that share one root cause - build scripts and
build artifacts have no repository-wide line-ending, executable-bit or ignore
policy. `core.autocrlf=true` with no root `.gitattributes` leaves 57 `*.sh`
files with CRLF in a Windows worktree, `demos/gpt-demo/build-linux-amd64.sh`
then fails with `-o: command not found`, 20 shell scripts are tracked
`100644` so the documented `./build-linux-amd64.sh` invocation fails with
*Permission denied* on a Linux checkout, and several demo binaries are not
ignored.

The same investigation showed the issue's third item - the freestanding
timing strategy - is broader than the text suggests. `demos/trace` and
`demos/gpt-demo` are deliberately built with `-nostdlib -ffreestanding`, but
`arch/timing/linux-amd64/timing.c` calls libc `clock_gettime`, so neither demo
can even link on Linux. Fixing that alone is not enough, and the gap was
verified end to end during exploration:

- Replacing the timing unit with a constant-returning stub still segfaults the
  demo. The crash is in `fun_trace_span_begin()`, because
  `arch/tls/linux-amd64/tls.c` is `static __thread` - compiler TLS needs a
  thread control block, and a `-nostdlib` process never sets `%fs`.
- With timing and TLS supplied, `demos/gpt-demo` still fails to link:
  `arch/gguf/linux-amd64/mmap.c` is a libc implementation (`open`, `fstat`,
  `mmap`, `close`) that does not even include `<stdint.h>` for `intptr_t`.
- After that, `arch/file/linux-amd64/page_size.h` resolves `sysconf`.

Dropping `-nostdlib` is explicitly not an option: the demos are freestanding
by design, as their build scripts document, and that constraint is the reason
the library avoids libgcc's emulated TLS. Every gap must be closed on the
freestanding side.

## What Changes

- Add a root `.gitattributes` that pins `*.sh` to LF and `*.bat` to CRLF in
  the worktree and in the index, independent of `core.autocrlf`; renormalize
  the index once and re-check it out. Delete the now-redundant
  `demos/pem-inspect/.gitattributes` (the root rule covers it); keep
  `demos/ini-config/.gitattributes` because it also pins a data file.
- Track every shell script in the repository with the executable bit. 20 are
  currently `100644`, including `demos/validate-demo.sh` and both `math` and
  `gpt-demo` architecture variants.
- Repair `tests/thread-pool/build-linux-amd64.sh`, which never linked on Linux:
  it omits the console and string sources its test uses for reporting.
- Repair the other 18 Linux test build scripts that never linked for the same
  reason, and the test bugs that only surfaced once they could run: stack
  buffers passed as read destinations (which the read API rejects), a missing
  fixture, and permission assertions on filesystems that do not enforce mode
  bits.
- Make `fun_read_file_in_memory` reject a read whose range exceeds the file
  size instead of mapping past the end and faulting on first access; the
  `file_permission` test exposed a SIGBUS on a zero-byte file.
- Replace the ad-hoc demo entries in `.gitignore` with one documented block
  that covers every demo artifact the scripts produce - Linux binaries,
  Windows `.exe` outputs, object files and the nested `gpt-demo/tools` build -
  so a local build never leaves untracked files.
- Rewrite `arch/timing/linux-amd64/timing.c` to reach `clock_gettime` through
  the Linux syscall interface (syscall 228) instead of libc, matching the
  existing `arch/async`, `arch/logging` and `arch/file` implementations. This
  removes the `<time.h>`/`_POSIX_C_SOURCE` dependency for every consumer, so
  `demos/trace` and `demos/gpt-demo` link freestanding; both functions
  SHALL return 0 if the syscall fails instead of leaving the timestamp
  uninitialized.
- Give `arch/tls/linux-amd64/tls.c` a freestanding implementation: hosted
  builds keep `__thread`, freestanding builds use a `%fs:0` slot in a block
  the arch layer owns.
- Install the main thread's TLS block in
  `arch/startup/linux-amd64/linux.c` with `arch_prctl(ARCH_SET_FS, ...)` before
  `cli_main`, and give each pool thread its own block in
  `arch/thread_pool/linux-amd64/thread_pool.c` via `CLONE_SETTLS` so thread
  values stay isolated and the block is released on join.
- Rewrite `arch/gguf/linux-amd64/mmap.c` as a raw-syscall open/fstat/mmap/close
  backend. `_gguf_platform_close()` gains the mapped length so
  `munmap`/`UnmapViewOfFile` release the mapping instead of silently failing
  with length 0; an `fd` of 0 is no longer treated as "no handle". The
  internal arch signature changes on both platforms; the public GGUF API is
  unchanged.
- Make `arch/file/linux-amd64/page_size.h` query the page size only in hosted
  builds and use the 4 KiB base page in freestanding builds, matching the
  `PAGE_SIZE` constant the Linux memory allocator already assumes.
- Add `tests/freestanding/`: one freestanding test source with Linux and
  Windows build scripts that checks the clock, arch TLS, per-thread TLS
  isolation inside the thread pool, and the main thread's value surviving
  worker activity. It is the regression guard for the crash above; there is
  currently no test that runs any of this code without a C runtime.
- Record the freestanding invariants (who owns `%fs`, which units must be
  linked, the 4 KiB fallback) in `AGENTS.md` so the next agent does not
  re-derive them by crashing.
- Add `demos/AGENTS.md` with the demo-specific rules an agent needs at the
  moment it opens a demo: freestanding demos keep `-nostdlib`, arch units must
  reach the kernel by syscall rather than libc, TLS goes through
  `arch/tls` only, build scripts stay LF and executable, new demo outputs join
  the ignore block, and `validate-demo` runs before a build. OpenCode loads a
  nested `AGENTS.md` on demand when files under `demos/` are read, so this
  guidance appears where the mistakes happen without growing the root file.

Explicitly out of scope: removing `-D_POSIX_C_SOURCE=200809L` from the
remaining scripts (other units may still need POSIX declarations), the
Windows freestanding TLS path (already `TlsAlloc`-based and verified working),
and any libc-free rewrite for units the two demos do not link.

## Capabilities

### New Capabilities

- `build-script-hygiene`: repository-wide rules for how build scripts are
  stored and how build artifacts are ignored - LF index and worktree for
  `*.sh`, CRLF for `*.bat` regardless of `core.autocrlf`, executable bit on
  every tracked shell script, and ignore rules covering every demo artifact.

### Modified Capabilities

- `freestanding-runtime`: Linux freestanding builds gain arch-owned thread-local
  storage (main thread via the startup unit, workers via the thread pool) with
  per-thread isolation while hosted builds keep runtime TLS, a page-size
  fallback that does not require libc, and a freestanding regression test that
  the platform runners execute.
- `timing`: the Linux implementation reaches `clock_gettime` through the
  syscall interface rather than libc, both functions return 0 when the clock
  cannot be read (an explicit exception to the monotonic guarantee), and
  `fun_timing_now_unix` is documented.
- `gguf`: `fun_gguf_close` releases the memory mapping with its real length on
  Linux, so the documented "close releases mmap" behavior actually holds.
- `file`: a read whose range exceeds the file size fails with an error on both
  platforms instead of mapping past the end of the file and faulting.
- `gpt-demo`: its documented Linux build now names the freestanding linkage
  the script actually uses and the fact that it must start.

## Impact

- Repository policy: new `.gitattributes`; `.gitignore` demo-artifact block
  (and the redundant `demos/gpt-demo/.gitignore` removed); file modes for 20
  scripts; `demos/pem-inspect/.gitattributes` removed.
- Test scripts and tests: 19 Linux build scripts gain their missing console
  and string sources; `tests/fileAppend`, `tests/file_durability` and
  `tests/stream` stop passing stack buffers as read destinations (and
  `fileAppend` seeds its own fixture); `tests/file_permission` skips
  assertions on filesystems that ignore mode bits.
- Library arch layer: `arch/timing/linux-amd64/timing.c`,
  `arch/tls/linux-amd64/tls.c`, `arch/startup/linux-amd64/linux.c`,
  `arch/thread_pool/linux-amd64/thread_pool.c`,
  `arch/gguf/linux-amd64/mmap.c`, `arch/file/linux-amd64/page_size.h`, and
  `include/fundamental/arch/tls.h` (one constant describing the block).
- Internal arch contract: `_gguf_platform_close()` gains a length parameter;
  both platform units and `src/gguf/gguf.c` call sites are updated. The only
  shipped-header change is the new documented `FUN_TLS_BLOCK_SIZE` constant in
  `include/fundamental/arch/tls.h`; no existing function, struct or documented
  API changes.
- Tests: new `tests/freestanding/` (Linux + Windows scripts) picked up
  automatically by both `run-tests-*` runners, and a Linux close test in the
  existing `tests/gguf/` directory that asserts the mapping is actually
  released.
- File read: `arch/file/linux-amd64/fileReadMmap.c` and
  `arch/file/windows-amd64/fileReadMmap.c` validate the requested range
  against the file size before mapping.
- Demos: `demos/trace` and `demos/gpt-demo` become buildable and runnable on
  Linux without linking a C runtime. No demo source changes.
- Documentation: `AGENTS.md` module notes and a new `demos/AGENTS.md` loaded on
  demand when an agent works under `demos/`.
```