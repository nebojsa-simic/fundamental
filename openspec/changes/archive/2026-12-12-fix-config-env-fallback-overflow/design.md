# Design

## Context

`fun_platform_env_lookup()` in the config module has three sources, in
order:

1. the `envp` vector captured at startup (`fun_arch_set_envp()`),
2. on Linux, `/proc/self/environ` read with the unit's raw-syscall
   `fun_platform_read_text_file()`,
3. on Windows, `GetEnvironmentVariableA()` with the caller's buffer.

Branch 2 is the defect from issue #9: the unit declares
`char env_buf[65536]` and calls

```c
fun_platform_read_text_file("/proc/self/environ", env_buf,
                            sizeof(env_buf), &bytes_read);
```

`fun_platform_read_text_file()` reads up to `max_size` bytes and always
terminates with `buffer[total] = '\0'` (both the Linux and Windows
implementations do this). Its contract is therefore "buffer must be at
least `max_size + 1` bytes". Branch 2 passes a buffer whose size equals
`max_size`, so when `/proc/self/environ` is 64 KiB or larger the
terminator lands one byte past the array.

Constraints that shape the fix:

- The arch unit is freestanding-capable: raw `SYS_read`/`SYS_open`, no
  libc, no allocation module. A fix must not pull in new dependencies.
- The two other `fun_platform_read_text_file()` call sites in
  `src/config/config.c` (`fun_config_load()` and `fun_config_set_ini()`)
  already allocate `CONFIG_INI_BUFFER_SIZE + 1` and pass
  `CONFIG_INI_BUFFER_SIZE`, i.e. they honor the contract. The fallback
  is the only violator.
- The Windows fallback cannot have this bug: it never reads a
  process-wide block into a fixed buffer.
- Branch 2 is not test-only: any consumer that links the config module
  without the startup unit, or that looks up configuration before
  startup captures `envp`, takes it.

## Goals / Non-Goals

**Goals:**

- Remove the out-of-bounds write for every possible environment block
  size, without changing lookup behavior, and make the size relation
  hold by construction rather than by two numbers agreeing.
- Make the `max_size + 1` contract explicit where the next caller will
  read it: the Linux unit and the shared prototype comment in
  `src/config/config.c`.
- Add an automated regression test for the exact trigger documented in
  the issue (environment block >= 64 KiB, `fun_arch_set_envp(NULL)`),
  covering blocks at the cap, names beyond the cap, names straddling the
  cap, and small blocks.

**Non-Goals:**

- No change to the public `config.h` API, result types, or error codes.
- No change to the Windows fallback (no defect, no behavior change).
- No redesign of `fun_platform_read_text_file()`'s parameter meaning
  (for example "capacity including terminator"); see Decisions.
- No change to the 64 KiB cap itself.

## Decisions

### Decision 1: Derive the read limit from the buffer, keep the 64 KiB cap

At file scope, next to the unit's other definitions:

```c
/* Bytes requested from /proc/self/environ when no envp was captured. The
 * buffer is one byte larger so the terminator written by
 * fun_platform_read_text_file() stays inside it. */
#define ENV_FALLBACK_CAPACITY 65536
```

and in `fun_platform_env_lookup()`:

```c
char env_buf[ENV_FALLBACK_CAPACITY + 1];
size_t bytes_read = 0;
int ret = fun_platform_read_text_file("/proc/self/environ", env_buf,
                                      sizeof(env_buf) - 1, &bytes_read);
```

The limit is computed from the object it writes into, so
`buffer[bytes_read]` is inside the array for any `bytes_read` the helper
can return (`bytes_read <= sizeof(env_buf) - 1`). If someone later
shrinks the array, the limit shrinks with it; if someone replaces the
array with an exactly-sized one, the limit becomes `capacity - 1` and the
write is still legal.

No post-read guard is added: the terminator is written *inside*
`fun_platform_read_text_file()` before the call returns, so a check on
`bytes_read` afterwards could only observe damage, never prevent it. The
safety of this path comes from the derived limit alone, which is why the
spec's criterion is the size relation rather than a runtime check.

Read-side note (analysis, no code change): the comparison in
`lookup_in_env_buffer()` (`for (j = 0; j < name_len; j++) if (e[j] != …)`)
is bounded by the terminator `fun_platform_read_text_file()` writes at
`env_buf[bytes_read]`, which is the `env_size` the fallback passes. The
loop therefore stops at that NUL before `i + j` can pass `env_size`, and
the `e[j]` read on the match branch is only reached when `j == name_len`
with `i + name_len <= env_size`. A truncated environment tail that shares
a long prefix with the requested name (the straddling block in Decision 3
is exactly that shape) is therefore a read inside the buffer, not past
it, and the ASan gate covers it.

Alternatives considered:

| Alternative | Why not |
|---|---|
| Keep `char env_buf[65537]` and pass `sizeof(env_buf)` | Still overflows: the helper writes `buffer[max_size]`, so the array must be at least `max_size + 1`; keeping array and limit equal just moves the bug one byte later. The safe form of this option is passing `sizeof(env_buf) - 1`, which is what this change does. |
| Redefine `fun_platform_read_text_file()` so `max_size` means total buffer capacity ("read at most `max_size - 1`") | Silent truncation change for both existing `+1` callers, which currently may read `CONFIG_INI_BUFFER_SIZE` bytes into a `CONFIG_INI_BUFFER_SIZE + 1` buffer. `fun_config_set_ini()` compares `bytes_read` against `file_size`, so an exactly-`CONFIG_INI_BUFFER_SIZE` file would start reporting a size mismatch. Two call sites would need auditing for a fix that is not needed. |
| Heap-allocate the buffer | The arch unit is freestanding and has no allocator in its dependency set; a malloc-sized fallback would need the memory module plus a new failure path. |
| Static buffer | Removes 64 KiB of stack use but makes concurrent lookups from multiple threads race on a shared buffer — a new (and worse) bug for a lookup that is currently re-entrant. |

### Decision 2: Keep the stack buffer

64 KiB of stack in a lookup function is existing behavior; the fix does
not need to change it. Typical Linux thread stacks are 8 MiB
(`ulimit -s` default; not a guarantee on every embedding), and this path
is normally taken only by consumers that do not link the startup unit or
look up config before startup runs. Replacing the stack buffer is a
separate performance decision and is out of scope.

### Decision 3: Regression test exercises the trigger, not just the arithmetic

The defect is only observable as memory corruption: pre-fix and post-fix
code read the same 65536 bytes and return the same values; the
difference is whether the terminator byte lands inside the array.
Behavioral assertions alone cannot distinguish the two, so the test has
two layers:

1. **Trigger-path assertions (run in every build; content differs by
   platform).**
   - Linux: the suite binary re-executes itself with `execve()` and a
     custom environment block, then calls `fun_platform_env_lookup()`
     after `fun_arch_set_envp(NULL)`. A name-crossing entry and a
     value-crossing entry cannot share one block: whichever comes first
     crosses the read limit, and every later entry then starts past the
     readable prefix. Each crossing therefore gets its own child:
     - `--child-big` (a variable name crosses the cap): a variable inside
       the cap resolves; `FUN_ENV_FALLBACK_INSIDE` (placed immediately
       before the straddling entry so it ends 11 bytes before the cap)
       resolves, showing the last complete entry under the boundary is
       readable; the straddling name is not found; a variable entirely
       past the cap is not found; an absent variable is not found.
     - `--child-cut` (a variable value crosses the cap): the variable's
       `name=` sits inside the cap and its value continues past it; the
       lookup succeeds and returns exactly the prefix inside the cap
       (29 characters with the mirrored cap), and a named entry past the
       cap is not found. Because the expected prefix is derived from the
       test's mirrored cap, a cap change in either direction changes the
       result and fails this child.
     - `--child-small` (one entry): the variable resolves to its exact
       value and an absent one is not found.
   - Windows: the same no-`envp` branch is checked against a value set
     and then removed with `SetEnvironmentVariableA()`; there is no
     fixed-size block and therefore no equivalent trigger.
2. **ASan gate (required verification step).** The same Linux binary
   built with `-fsanitize=address` must exit 0 with no sanitizer output.
   This is the only mechanism that observes the one-byte write; the
   build script fails if the sanitizer flags do not actually instrument
   the binary. ASan is not installed in the local WSL Fedora toolchain,
   so the gate runs in the `docker.io/library/gcc:14` podman image.

Spike findings (run during explore):

- The pre-fix reproduction under ASan, with a ~70 KiB `execve()`
  environment, was captured with:

  ```bash
  # repo mounted at /w in the container
  podman run --rm -v <repo>:/w -w /w docker.io/library/gcc:14 \
    bash -c 'gcc -fsanitize=address -g -O0 <sources> -o /tmp/t &&
             ASAN_OPTIONS=detect_leaks=0 /tmp/t'
  ```

  and produced:

  ```
  ERROR: AddressSanitizer: stack-buffer-overflow ... WRITE of size 1
      #0 fun_platform_read_text_file env.c:212
      #1 fun_platform_env_lookup      env.c:143
  Address ... is located in stack of thread T0 at offset 65600 in frame
      #0 fun_platform_env_lookup env.c:109
      [64, 65600) 'env_buf' (line 141) <== Memory access ... overflows
  ```

  With the Decision 1 change applied to the same file, the same build
  and environment exit 0 with no sanitizer output, while still
  resolving the first variable and rejecting the one past the cap. The
  plain (non-sanitized) build passes both before and after the fix.
- A plain `-fstack-protector-all` build does **not** detect the
  overflow. With GCC 14 at `-O0`, a 65536-byte local array is 16-byte
  aligned, so the canary sits at `rbp-8` and the overflow byte lands at
  `rbp-16` in padding.
- Valgrind memcheck does not detect it either: the byte is inside the
  thread's stack mapping, so memcheck sees addressable memory
  (`valgrind -q ./spike` exits 0 on the overflowing build).
- The WSL Fedora toolchain cannot build ASan binaries
  (`/usr/lib64/libasan.so.8.0.0` is absent; the gcc stub `libasan.so`
  only references it), which is why the sanitizer gate runs in the
  container image instead of the host toolchain.

### Decision 4: Platform test units instead of `#ifdef` in shared test code

`tests/config/test_config.c` is shared by both platform builds and must
stay free of platform guards (AGENTS.md). The regression test therefore
follows the existing test-scoped arch-unit pattern
(`tests/test_peer_<platform>.c`):

- `tests/config/env_fallback_test.h` declares
  `void fun_test_env_fallback_run(int argc, char **argv, int *passed, int *failed);`
- `main()` in `test_config.c` changes from `int main(void)` to
  `int main(int argc, char **argv)` and calls the hook once, passing its
  counters so the suite summary includes the new checks.
- The Linux unit re-executes itself with `execve()`. It resolves its own
  path with `readlink("/proc/self/exe")` and falls back to `argv[0]` when
  that fails, and distinguishes the child by `argv[1]` (`--child-big`,
  `--child-cut`, `--child-small`). The child runs its checks, flushes the
  console, and `_exit()`s with its failure count, so it never re-enters
  the suite and never re-executes itself again. An `execve()` failure
  exits the child with 127, which the parent reports as a failed check.
- The Linux unit mirrors the cap as its own `FALLBACK_CAPACITY` constant
  (documented as mirroring `ENV_FALLBACK_CAPACITY`) instead of importing
  an internal symbol, and the `--child-cut` expectations are derived from
  it: a cap increase lengthens the readable value prefix and a decrease
  shortens it or drops the entry past the limit, so either direction
  fails that child. The big child additionally detects large changes
  because the straddling name stops crossing the cap.
- Child processes print one advisory `✓`/`FAIL:` line per internal check
  for diagnosis, but they cannot touch the parent's counters. The hook
  counts exactly one result per child run (big, cut, small) in
  `*passed`/`*failed`; the parent's layout assertions (block size,
  straddle offset) are folded into the corresponding child's single
  result, so suite totals equal the parent-side lines and a failing child
  also prints its own `FAIL:` lines.
- The Windows unit implements the same hook with `SetEnvironmentVariableA()`
  checks and ignores `argc/argv` (`(void)` casts to stay warning-free
  under `-Wall -Wextra`).

## Risks / Trade-offs

- **64 KiB stack frame retained.** Unchanged from before; moving the
  buffer to the heap would need allocator plumbing in a freestanding
  unit. Accepted.
- **Sanitizer gate depends on a container image.** The podman image is
  already present locally and the run is one command; if a future
  environment lacks both ASan and podman, only the plain trigger-path
  layer runs, which cannot observe the write. Recorded as a known limit
  rather than hidden.
- **Re-exec in the test depends on `/proc`.** It is Linux-only by
  construction (same as the code under test); the Windows unit uses a
  different, narrower check.
- **Environment size assumptions.** Per-string size is bounded by
  `MAX_ARG_STRLEN` (128 KiB on Linux); the ~70 KiB padding entry is well
  under it and the total block is far under `ARG_MAX` (typically 2 MiB).
  An `execve()` `E2BIG` would surface as child exit 127 and fail the
  test, not pass silently.
- **Two environments, two code paths in one test file.** The big-block
  child and the small-block child share the same binary; the extra
  branch is contained in one platform file.