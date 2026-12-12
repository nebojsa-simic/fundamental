# Design

## Context

See `proposal.md` - Why. Constraints that drive every decision here:

- `demos/trace` and `demos/gpt-demo` are built with `-nostdlib -ffreestanding`
  on both platforms and must stay that way. That rules out libc, `libgcc`,
  the C runtime and libgcc's emulated TLS runtime (`__emutls_get_address`).
- The repo already has raw-syscall precedents for Linux-amd64 that this change
  follows rather than inventing: `arch/async/linux-amd64/async.c`,
  `arch/logging/linux-amd64/logging.c`, `arch/file/linux-amd64/fileAppend.c`
  and `arch/file/linux-amd64/syscall_nums.h`.
- `arch/memory/linux-amd64/memory.c` already hardcodes a 4 KiB page size.
- Hosted builds (tests, most demos) must keep working exactly as they do now,
  including compiler TLS supplied by the C runtime.
- `.gitattributes` and `.gitignore` changes are repository policy; they must
  be verifiable with plain `git` commands and must not depend on any one
  developer's `core.autocrlf`.

## Goals / Non-Goals

Goals:
- Both freestanding Linux demos link and run with `-nostdlib`.
- Arch TLS keeps per-thread isolation, including inside thread-pool workers.
- One policy for shell/batch line endings, executable bits and ignored
  artifacts, verifiable from a Windows checkout.
- A regression test that exercises the freestanding runtime without a C
  runtime.

Non-goals (design-level):
- No change to any existing public function signature, struct layout or ABI.
  The one shipped-header change is a new documented size constant
  (`FUN_TLS_BLOCK_SIZE`) in the arch TLS header; the only signature change is
  the internal `_gguf_platform_close`.
- No new capability for the `trace` demo: it has no capability of its own
  today (the `trace` spec covers the tracer library, not the demo), so its
  freestanding build stays an acceptance check in the task list rather than an
  invented spec requirement.
- No freestanding rewrite of units the two demos do not link.
- No attempt to support a freestanding Linux binary that omits the library's
  startup unit (there would be no boot path or TLS installation).

## Decisions

### 1. Timing: raw `clock_gettime` syscall in the arch unit

Keep `arch/timing/linux-amd64/timing.c` as the single implementation, but read
the clock with syscall 228 through inline asm and a local
`struct timespec`, exactly as `arch/async` and `arch/logging` already do.

- Alternatives: dropping the unit from the demos is impossible because both
  call `fun_timing_now_ns`; linking libc contradicts the freestanding
  requirement; adding a second "freestanding" timing unit would fork behavior
  and force build-script switches.
- Failure semantics: check the syscall return and return 0. The previous code
  ignored the result and returned an uninitialized `timespec`, so 0 is both
  safer and testable. 0 is not a valid timestamp for the two call sites that
  consume `fun_timing_now_unix`: `src/crypto/x509.c` compares it against
  certificate validity windows, so a failure fails the chain closed rather
  than accepting it, and `src/network/network.c` already weak-symbol
  falls back to 0 when the timing unit is absent. Those call sites are
  documented here, not changed.

### 2. TLS: arch-owned `%fs` block, installed by startup and the thread pool

`arch/tls/linux-amd64/tls.c` keeps the existing `__thread` implementation when
`__STDC_HOSTED__` is 1 (glibc owns `%fs`, nothing changes for tests) and uses a
`%fs:0` slot when it is 0. The block layout is a new constant in
`include/fundamental/arch/tls.h`: 64 bytes, slot 0 holds the `uint64_t`.

- Main thread: `arch/startup/linux-amd64/linux.c` installs a static, zeroed
  `.bss` block with `arch_prctl(ARCH_SET_FS, ...)` before `cli_main`. A static
  block avoids an allocation that could fail before any error reporting
  exists; `.bss` is already zeroed by the kernel's mapping.
- Workers: `arch/thread_pool/linux-amd64/thread_pool.c` allocates a block per
  thread from the memory module (anonymous `mmap`, so already zeroed), passes
  it as the `tls` argument with `CLONE_SETTLS`, and frees it in the join path
  and on the error paths. This whole path is compiled only when
  `__STDC_HOSTED__` is 0. Hosted builds keep the current behavior - no TLS
  block, no `CLONE_SETTLS` - because in a hosted process `%fs` belongs to the
  C runtime: repointing it at a private block would break `errno` and every
  other `%fs`-relative access in those workers. The same sources are compiled
  into `tests/thread-pool` and `tests/compute`, so the gate is what keeps
  hosted behavior byte-for-byte unchanged.
- Alternatives rejected: lazy self-initialization inside `tls.c` (needs a
  syscall per access before initialization, and a global "ready" flag breaks
  if a worker initializes first); a linker-provided TLS segment
  (`_TLS_END`) (unavailable without a C runtime and not portable to the
  project's hand-written startup); documenting a crash (unacceptable - see the
  user's explicit instruction to keep `-nostdlib`).
- Why `%fs:0` and not an offset: this project owns the entire block in a
  freestanding process, and it is the only `__thread`/TLS consumer in the tree
  (`grep` over `src/`, `arch/`, `include/` finds exactly one). Slot 0 keeps
  the asm trivial and the ABI documentable.

### 3. GGUF: raw-syscall mmap backend, close takes the mapped length

Rewrite `arch/gguf/linux-amd64/mmap.c` with `open`/`fstat`/`mmap`/`munmap`/
`close` syscalls and the local `struct stat` already used by
`arch/file/linux-amd64/fileAppend.c`. Two defects are fixed while the file is
open:

- `_gguf_platform_close` currently calls `munmap(view, 0)`, which always fails,
  leaking the mapping. The mapped length is already known by the caller
  (`GGufFile.mapped_size`), so the internal signature becomes
  `_gguf_platform_close(void *data, uint64_t mapped_size, void *handles[2])`.
  Windows ignores the length (`UnmapViewOfFile` does not need it).
- The Linux backend stores the descriptor in `handles[0]`, but tested it with
  `if (handles[0])`, so descriptor 0 (possible when stdin is closed) was never
  closed. The Linux backend now stores `fd + 1` and decodes on close; the
  encoding stays private to that file, and nothing outside passes handles
  around.
- Alternatives: keeping libc here and linking the gguf unit against libc would
  split the demo's linkage model; keeping the 0-length `munmap` would leave the
  leak the review explicitly brought into scope.

### 4. Page size: hosted `sysconf`, freestanding 4 KiB

`get_page_size()` in `arch/file/linux-amd64/page_size.h` keeps
`sysconf(_SC_PAGESIZE)` under `__STDC_HOSTED__` and returns 4096 otherwise.

- Rationale: `arch/memory/linux-amd64/memory.c` already defines
  `PAGE_SIZE 4096`; the library therefore already assumes a 4 KiB base page on
  this target. Reading `AT_PAGESZ` from auxv would be more general but requires
  startup to walk the auxv and expose a new arch entry point - more surface
  than this defect justifies.
- Consequence: on an exotic x86-64 kernel configured with 16/64 KiB base
  pages, mmap offsets computed in a freestanding build could fail alignment;
  the file units surface that as their normal error path, and hosted builds
  (which query the real value) are unaffected.

### 5. Line endings: root `.gitattributes`, one renormalization

Root `.gitattributes`:

```
# Shell scripts execute under bash/sh on every platform: LF.
*.sh text eol=lf
# Batch scripts run under cmd.exe: CRLF in the worktree.
# Git still stores the normalized LF form in the index.
*.bat text eol=crlf
```

- `text` marks the files as text so Git normalizes; `eol=` fixes the worktree
  form regardless of `core.autocrlf`.
- Because the index already stores LF for these files, `git add --renormalize`
  produces no blob changes (verified in a scratch repository); the commit is
  the `.gitattributes` file itself, and the worktree is corrected by one
  `git rm --cached -r . && git reset --hard` cycle.
- `demos/pem-inspect/.gitattributes` is deleted because the root rule covers
  its only entry; `demos/ini-config/.gitattributes` stays because it also pins
  `ini-config.ini` to LF.

### 6. Executable bits: index modes, not filesystem permissions

Windows checkouts cannot rely on filesystem modes, so the policy is expressed
in the index with `git update-index --chmod=+x` for every tracked `*.sh`.
Verification is `git ls-files -s '*.sh'` showing only `100755`.

While verifying the hosted suites that guard the TLS gate,
`tests/thread-pool/build-linux-amd64.sh` turned out never to link: it compiles
a console-reporting test without the console or string sources. A test script
that cannot build is the same defect class as one that cannot execute, so it
is repaired here rather than filed separately.

Repairing it exposed the same omission in 18 more Linux test scripts
(`collections`, `fileAppend`, `file_concurrent`, `file_durability`, `json`,
`memory`, `network-server`, `object-pool`, `platform`, `rbtree`, `set`,
`stream`, `stringConversion`, `stringOperations`, `stringSubstring`,
`stringTemplate`, `sync`, `tsv`). They are fixed with the same source-list
addition. Because those tests had not compiled for a long time, three of them
had latent bugs that only appeared once they could run - stack buffers passed
as read destinations where the read API requires library-allocated memory
(`fileAppend`, `file_durability`, `stream`), a missing fixture
(`fileAppend`), and permission assertions that only hold where the filesystem
enforces mode bits (`file_permission`). The tests are repaired rather than
skipped, and `file_permission` skips its permission assertions only where the
OS reports the file as readable/writable despite the mode.

### 7. Ignore rules: one explicit, documented block

Replace `demos/*/demo` and `demos/*/pem-inspect` with a block of `demos/`-scoped
entries covering every artifact the demo scripts produce: `demo` and
`demo.exe`, `bignumber-calc` and `.exe`, `github-fetch` and `.exe`,
`pem-inspect` and `.exe`, `gzip-decompress.exe`, `untar.exe`,
`gguf-probe.exe`, `meta-probe.exe`, `tools/inspect_gguf.exe`, plus `*.o`.
Linux-side binaries are listed only for demos that have a Linux build script;
Windows-only demos contribute only their `.exe` form. Every entry keeps the
`demos/` prefix so a file named `demo` elsewhere in the repository is not
hidden. `tests/` artifacts and the global `*.exe`/`*.o` rules stay as they are,
and the now-redundant `demos/gpt-demo/.gitignore` (its only rule is `demo.exe`)
is deleted.

- Alternative rejected: a broad `demos/*/*`-style wildcard, which would hide
  newly added source or fixture files instead of just build outputs.

### 8. Test: one freestanding source, two platform build scripts

New `tests/freestanding/` with `test.c`, `build-linux-amd64.sh` and
`build-windows-amd64.bat`, both using `-nostdlib -ffreestanding` and the
library's startup unit, following `tests/stackprobe` as the closest precedent.

- The test asserts: sane `fun_timing_now_unix`, nonzero monotonic
  `fun_timing_now_ns`, clock advance during a busy wait, TLS starts at zero,
  set/get roundtrip, worker isolation from the main thread's slot, and the
  main thread's value surviving pool activity.
- Work is submitted through the public thread-pool API. `fun_thread_pool_submit`
  rejects a null payload and sizes in-flight work by worker slots, so the test
  submits one job per worker with a heap-allocated payload.
- Why not extend `tests/thread-pool` or `tests/trace`: both are hosted builds
  (`__STDC_HOSTED__` = 1), so they would exercise compiler TLS and the libc
  clock - exactly the paths that already work and the ones that hid this bug.

### 9. Demo guidance lives in `demos/AGENTS.md`, next to the traps

OpenCode loads an `AGENTS.md` placed below the workspace on demand: reading or
listing anything under `demos/` loads it, nearest-first, combined with the root
file rather than overriding it. That makes `demos/AGENTS.md` the right place
for rules that only matter while editing a demo, and keeps the root file from
growing another section that agents must read for unrelated work.

The file is written as short, imperative rules with the verification command
beside each, because the failure modes here are silent rather than obvious:

- Never drop `-nostdlib`/`-ffreestanding` from `demos/trace` or
  `demos/gpt-demo`; a link failure means an arch unit is wrong, not that the
  linkage model should change.
- Never call libc from an arch unit a freestanding demo links; use the raw
  syscall shape from `arch/async`, `arch/file` and `arch/gguf`.
- Never reintroduce `__thread`/`_Thread_local` outside `arch/tls`; in
  freestanding Linux builds `%fs` belongs to the arch layer, the startup unit
  installs the main block, and pool threads get their own block.
- Never reach the clock through libc; the timing unit uses the syscall.
- Never add `sysconf` for page size; freestanding builds use the 4 KiB base.
- Build scripts stay LF and executable; do not add per-directory
  `.gitattributes` files for `*.sh` - the root policy covers them (the
  existing `demos/ini-config/.gitattributes` stays because it also pins
  `ini-config.ini`).
- New demo output names go into the documented `.gitignore` block.
- Run `validate-demo` before building and remove generated binaries after a
  verification run.

The root `AGENTS.md` keeps the one-line invariant (who owns `%fs`, link the
startup unit, raw-syscall clock, 4 KiB page); this file carries the operational
checklist that only matters while editing a demo. The overlap is deliberate:
the root file must be correct for anyone touching `arch/`, the demo file must
be actionable without scrolling.

A nested file's edits are not re-read in a session that already loaded it, so
the note tells the reader to restart the session when the guidance changes.

### 10. GGUF mapping release is verified, not assumed

`tests/gguf/` already exists, but its `test_gguf.c` opens the 20-billion
parameter GPT-OSS model (gitignored under `models/`), so it is Windows-only
today (no Linux script, no distributed model). This change adds a
`build-linux-amd64.sh` to that directory plus a self-contained
`test_gguf_close_linux.c` producing the Linux `test` binary. The two platforms in
that directory therefore build different programs on purpose: the Windows
script keeps the model-dependent suite, the Linux one runs the model-free
close check. That is stated in both scripts' headers so the next reader does
not mistake it for drift.

The close test crafts a minimal 24-byte GGUF header in a fixed `/tmp` file,
opens it with `fun_gguf_open`, and inspects `/proc/self/maps`. It asserts the
file path appears in the maps while the file is open and disappears after
`fun_gguf_close`. That is the only observation that distinguishes a real
`munmap(view, size)` from the previous `munmap(view, 0)`, which fails silently
and still links.

File and `/proc` I/O use raw syscalls in the Linux-only source rather than the
library's async file API: a spike showed `fun_read_file_in_memory` cannot read
`/proc/self/maps` (the mmap path returns ENODEV for a proc file, and the API
demands an exact byte count for a file with no size), while the io_uring path
has no other callers and is environment-dependent. Raw syscalls make the test
deterministic and keep the source list small (gguf, memory, string operations,
console).

A Windows counterpart of the close assertion is not added: `UnmapViewOfFile`
does not take a length, so there is nothing length-specific to verify there.
The `fd + 1` encoding that makes descriptor 0 a valid handle is defensive
hardening kept out of the spec: a portable test cannot force descriptor 0, so
it is traced in review rather than asserted.

### 11. Reads past EOF validate the range instead of faulting

`tests/file_permission` crashed with SIGBUS on WSL's DrvFs because the mode
`0000` file was still readable there, so the mmap read path mapped a 1024-byte
region over a zero-byte file and the first copy touched a page with no backing
data. The same defect exists on Windows, where touching a view past EOF raises
an in-page exception.

Both mmap read strategies now validate `offset + bytes_to_read` against the
file size (`fstat` on Linux, `GetFileSizeEx` on Windows) and complete with
`ASYNC_ERROR` / `ERROR_CODE_INDEX_OUT_OF_BOUNDS` when the range exceeds the
file. The io_uring path already handles short reads, so it is unchanged.

- Alternatives rejected: catching SIGBUS/SEH (not portable, gives no error
  result to the caller, and cannot run cleanup in the async state machine);
  zero-filling the tail (silently invents data the caller did not ask for).
- `tests/fileRead` gains explicit Linux cases for both "buffer larger than
  file" and "offset past EOF"; the Windows suite already asserted both, so it
  becomes deterministic rather than incidental.

## Risks / Trade-offs

- [Freestanding `%fs` ownership is an ABI invariant] → Documented in
  `include/fundamental/arch/tls.h` and `AGENTS.md`; the only freestanding
  consumers are the two demos and the new test, all of which link the startup
  unit. A future freestanding binary that skips startup has no boot path
  anyway.
- [Hard-coded 4 KiB page size in freestanding builds] → Matches the memory
  allocator's existing assumption; hosted builds still query the real value.
- [`arch_prctl` failure at startup is ignored] → The call hands the kernel an
  address of a static `.bss` object inside the loaded image, which cannot fail
  for this target; there is no reporting channel before `cli_main`.
- [`.bat` files appear in the worktree diff after re-checkout] → Expected
  one-time churn; the index content does not change, and `git status` stays
  clean because CRLF is the declared worktree form.
- [New test adds a directory to both runners] → Intended; it is the only
  coverage of the freestanding clock/TLS/thread-pool path and runs in a few
  milliseconds.
- [A file truncated after the size check can still fault] → Inherent to mmap:
  the check bounds the range to the size observed when the read starts, which
  removes the deterministic case (short or empty file). The spec and the
  `fileRead` tests state it that way rather than promising immunity to
  concurrent truncation.
- [Hosted thread pool could be disturbed] → The TLS block allocation and
  `CLONE_SETTLS` are compiled only when `__STDC_HOSTED__` is 0; the hosted
  suites (`tests/thread-pool`, `tests/compute`) build and run the same sources
  unchanged and are part of the QA gate.
- [gguf internal signature change] → Both platform units and all three
  call sites are updated in the same commit; `gguf.c` already carries
  `mapped_size`, so no new state is added.

## Migration Plan

1. Land `.gitattributes` and the policy files together with the code.
2. After committing, run `git rm --cached -r . && git reset --hard` once in
   the primary worktree to rewrite CRLF files to LF (and `.bat` to CRLF).
   A pull alone does not rewrite existing files, because renormalization
   produces no blob changes - the worktree stays CRLF and `git status` stays
   clean, so the re-checkout (or a fresh clone) is what applies the policy.
3. Rollback is a single revert: the runtime changes are additive to arch units
   and the internal signature change is confined to this repository.

## Open Questions

None. Every assumption above was exercised during explore (freestanding timing
link, the TLS crash reproduced and fixed, `demos/trace` exit 0, `gpt-demo`
build and usage output, a 7-check freestanding test passing on Linux and
Windows, the `/proc/self/maps` observation with raw syscalls, and the git
renormalization cycle in a scratch repository). The one item verified by
construction rather than by spike is the hosted thread-pool gate, which is a
compile-time branch that leaves the hosted code path untouched and is covered
by the existing suites in QA.