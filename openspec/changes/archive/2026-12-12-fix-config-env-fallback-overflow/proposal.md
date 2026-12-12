# Proposal

## Why

GitHub issue #9
(https://github.com/nebojsa-simic/fundamental/issues/9): the Linux
environment fallback in `arch/config/linux-amd64/env.c` reads
`/proc/self/environ` into an exactly-sized 64 KiB stack array while
passing that same size as `fun_platform_read_text_file()`'s read limit.
That helper always terminates the buffer with `buffer[total] = '\0'`, so
a 64 KiB-or-larger environment block makes it write one byte past the
end of the array — a stack out-of-bounds write inside a configuration
lookup.

The defect is pre-existing (surfaced during the security review of #7,
not introduced by it). It is latent because it needs both an environment
block of at least 64 KiB and a process that never captured `envp` at
startup, but a one-byte stack corruption in a lookup path should not wait
for a convenient process shape.

## What Changes

- Size the fallback buffer to honor the documented contract — a buffer
  passed to `fun_platform_read_text_file()` must hold `max_size` bytes
  plus a terminator — and derive the read limit from the buffer
  (`sizeof(env_buf) - 1`) so the two cannot drift apart again. The
  bounded constant stays visible as `ENV_FALLBACK_CAPACITY` (64 KiB); the
  buffer becomes `ENV_FALLBACK_CAPACITY + 1` bytes.
- Document the `max_size + 1` contract on the Linux unit and on the
  shared `fun_platform_read_text_file()` prototype in
  `src/config/config.c`.
- Add a platform-unit regression test wired into the existing
  `tests/config` suite:
  - Linux re-executes the suite binary with three custom environment
    blocks — one where a variable name straddles the 64 KiB cap, one
    where a variable value straddles it, and one small block — and checks
    the fallback through `fun_arch_set_envp(NULL)`: variables inside the
    cap resolve, names beyond or straddling the cap do not, a value that
    crosses the cap comes back as its prefix, small blocks are unaffected.
  - Windows checks the same no-`envp` fallback branch against a value it
    sets and removes with `SetEnvironmentVariableA()`.
- Make the ASan run on the Linux trigger test a required verification
  step (it is the only detector for the one-byte write; see design.md).

No public API change, no behavior change for any environment block
smaller than 64 KiB, and truncation of larger blocks is unchanged.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config`: adds requirements that the Linux environment fallback never
  writes outside its storage and that its truncation behavior at the
  capacity boundary is explicit (names and values), and qualifies the
  existing "Cross-Platform Consistency" scenario — it wrongly claims
  Linux env access uses `getenv()` — while enumerating the pre-existing
  Windows/Linux divergences for environment values (a value too long for
  the caller's buffer, or a name or value lying beyond the Linux
  fallback's 64 KiB prefix) as known deviations rather than promises of
  identical output.

## Impact

- `arch/config/linux-amd64/env.c` — fallback buffer size, derived read
  limit, contract documentation.
- `src/config/config.c` — shared prototype contract comment.
- `tests/config/` — new `env_fallback_test.h` hook, one platform unit per
  OS (`test_env_fallback_linux-amd64.c`, `test_env_fallback_windows-amd64.c`),
  `test_config.c` `main()` gains `argc/argv` and calls the hook, and both
  build scripts compile their platform unit.
- `tests/config/build-linux-amd64.sh` — honors `CFLAGS_EXTRA` /
  `LDFLAGS_EXTRA` and fails loudly when an ASan request does not produce
  an instrumented binary.
- Windows runtime behavior is untouched:
  `fun_platform_env_lookup()` there uses `GetEnvironmentVariableA()` with
  a caller buffer and has no such read.
- Known deviations left in place (documented, not fixed):
  - when a resolved value does not fit the caller's `buf_size`, Linux
    copies the prefix that fits and succeeds while Windows reports
    "not found";
  - when the Linux fallback is in use, a name whose `name=` text lies
    past the first 64 KiB of the process environment block is not found
    (Windows would find it), and a value that continues past that prefix
    is returned truncated to it.

  Reconciling either is a separate behavior change.
- No header, struct, or error-code changes; vendored consumers
  (`fundamental-cli`) see identical source layout.