# Design

## Context

`Path` stores components as a caller-provided `const char **` with no
capacity field (`path.h`). `fun_path_from_string()` and `fun_path_join()`
bound themselves with a literal `max_components = 256`, so the destination
array size is invisible to the implementation. `fun_config_load()` passes
16- and 20-entry arrays and ignores both return values;
`fun_tls_roots` passes 64 entries. An executable directory with 17+
components therefore writes past the array before any file is opened.

On the file side, the three Linux config helpers disagree: the size probe
and the write use `O_NOFOLLOW`, the read does not, and nothing checks that
the opened object is a regular file. On Windows, `CreateFileA()` follows
symbolic links unless `FILE_FLAG_OPEN_REPARSE_POINT` is set, so the
existing reparse-point check in the size/write helpers inspects the
target, not the link.

## Goals / Non-Goals

**Goals:**
- Make the Path component bound explicit and shared, so no caller can
  under-size an array silently.
- Make "INI target is a regular file, not a link" true on both platforms
  for read, size and write, without blocking on FIFOs.
- Fix the empty-environment-variable ambiguity on Windows.
- Reduce the chance of silently reverting the #9 buffer fix.

**Non-Goals:**
- Redesigning `Path` to carry a capacity field (API/ABI change for every
  consumer); a shared constant plus compile-time assertions is enough to
  remove the overflow class inside this repository.
- Changing value-truncation semantics (buffer-size/64 KiB prefixes): that
  needs an API decision and is tracked separately.
- Making a full env/CLI value-pool exhaustion fail closed: also tracked
  separately (needs an error channel through the getters).
- Allowing hardlinked INI files to be refused on Linux (`O_NOFOLLOW` does
  not cover hardlinks; `fs.protected_hardlinks` mitigates).

## Decisions

### Decision 1: `FUN_PATH_MAX_COMPONENTS` constant, not a new API parameter

Add `#define FUN_PATH_MAX_COMPONENTS 256` beside the `Path` type, use it in
`path.c` for both bounds, and size every in-repo destination array from it:

```c
const char *exe_dir_comps[FUN_PATH_MAX_COMPONENTS];
const char *joined_comps[FUN_PATH_MAX_COMPONENTS + 1];
_Static_assert(sizeof(exe_dir_comps) / sizeof(exe_dir_comps[0]) ==
                   FUN_PATH_MAX_COMPONENTS,
               "path component capacity mismatch");
```

`fun_config_load()` now checks both conversions and treats a failure as
"no INI source" (leaving `ini_path_valid` false), and `tls_roots.c` sizes
its array from the constant. Extract.c already uses 256 and is switched to
the constant for consistency.

Alternative considered: add a `capacity` parameter to
`fun_path_from_cstr()`/`fun_path_join()`. Correct long-term, but it changes
the public signature of two functions used by demos, tests and the TLS
module, for the same protection the constant provides to in-repo callers.
An out-of-tree caller passing a small array remains a caller error, which
the header now documents.

### Decision 2: Require a regular file in all three Linux helpers

`fun_platform_read_text_file()` switches to
`O_RDONLY | O_NOFOLLOW | O_NONBLOCK`; the size probe and the write open
gain `O_NONBLOCK` (they already use `O_NOFOLLOW`). Each helper then
`fstat`s the descriptor and requires `S_ISREG` before doing anything else.

The arch unit is freestanding, so `struct stat` is declared locally for
x86-64 (the only supported Linux target) and `SYS_fstat` (5) is called
directly; only `st_mode` is read. A non-regular object returns `-2`
(other error); a symlink fails at `open()` and returns `-1` (absent),
matching the write-side contract.

`O_NONBLOCK` is what prevents the FIFO hang: `open()` on a FIFO with no
reader returns immediately with `ENXIO` for `O_WRONLY`, and the
subsequent `fstat`/`S_ISREG` check rejects `O_RDONLY` FIFOs before any
read. On regular files `O_NONBLOCK` has no effect.

This also removes the `lseek()`-on-directory case from issue #12: a
directory is not `S_ISREG`, so the size query reports `-2` and
`fun_config_set_ini()` returns `WRITE_FAILED` instead of
`BUFFER_TOO_SMALL`.

### Decision 3: `FILE_FLAG_OPEN_REPARSE_POINT` on every Windows config handle

Add the flag to the `CreateFileA()` calls in `fun_platform_read_text_file()`,
`fun_platform_get_file_size()` and `fun_platform_write_text_file()`, and
apply `fun_platform_is_reparse_point()` to the read path as well. With the
flag, the handle refers to the link itself, `GetFileInformationByHandle()`
reports `FILE_ATTRIBUTE_REPARSE_POINT`, and the existing refusal works as
documented. Regular files are unaffected.

Windows does not let ordinary users create symlinks without privilege, so
the automated test covers the regular-file path (the flag must not break
normal reads/writes); the link refusal is covered by code review.

### Decision 4: Empty environment variable via `GetLastError()`

`GetEnvironmentVariableA()` returns 0 both for "not found" and for an
empty value. After a 0 return the helper checks
`GetLastError() == ERROR_ENVVAR_NOT_FOUND`: if so, report `-1`; otherwise
write `""` and report success. Windows documentation defines this
discrimination; Linux already returns success with `""`.

### Decision 5: One env-fallback read helper

Replace the direct call with

```c
static int read_environ_block(char *buffer, size_t capacity, size_t *out_len)
{
    if (capacity < 2)
        return -1;
    return fun_platform_read_text_file("/proc/self/environ", buffer,
                                       capacity - 1, out_len);
}
```

called as `read_environ_block(env_buf, sizeof(env_buf), &bytes_read)`.
The "minus one for the terminator" rule now lives in exactly one place, so
a revert has to reintroduce the bug inside the helper rather than at the
call site, and the buffer-size relation is asserted at compile time.

## Risks / Trade-offs

- **Symlinked INI files stop working on read** (they already failed on
  write). Deployments that symlink their config into place must copy it or
  point the app at a real file. Documented in `config.h` and the spec.
- **Hardlinks are still readable/writable on Linux.** Refusing them would
  require comparing `st_nlink`/inode ownership; out of scope, mitigated by
  the kernel's `fs.protected_hardlinks`.
- **Local raw `struct stat` layout.** Valid for x86-64 Linux only, which is
  the sole Linux arch unit. A new Linux architecture would need its own
  definition at the same time as its other syscall tables.
- **`FUN_PATH_MAX_COMPONENTS` is a hard limit.** Paths with more than 256
  components are rejected rather than handled; this matches the previous
  implementation's internal limit and is far above any real path
  (`PATH_MAX` is 4096 bytes).
- **Deferred**: value-truncation semantics and value-pool fail-open are
  recorded as follow-up issues because both need an API/error-channel
  decision.