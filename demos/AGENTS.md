# AGENTS.md - Demo Applications

Repo-wide rules live in the root `AGENTS.md`. This file is loaded when you work
under `demos/` and only covers the traps that bite here.

## Never give up `-nostdlib`

`trace` and `gpt-demo` are freestanding demos on purpose. If a build fails,
fix the library unit that reaches libc - do not drop `-nostdlib`/
`-ffreestanding`, do not link a C runtime, and do not add libgcc. Never pass
`-ffreestanding` to a build that still links libc: the arch TLS layer decides
who owns `%fs` from that macro, and mixing the two corrupts the C runtime's
thread state.

- Clock: `arch/timing/linux-amd64/timing.c` uses the `clock_gettime` syscall.
  If a build complains about `clock_gettime` or `CLOCK_MONOTONIC`, that unit
  regressed - do not add `-D_POSIX_C_SOURCE`.
- TLS: only `arch/tls` may touch thread-local storage. Freestanding Linux
  builds own `%fs`: the startup unit installs the main block and the thread
  pool installs one per worker with `CLONE_SETTLS`. A freestanding demo must
  link `arch/startup/linux-amd64/linux.c`. Never use `__thread` or
  `_Thread_local` outside `arch/tls`.
- File/GGUF units linked by a freestanding demo use raw syscalls. Do not add
  `sysconf`, `open`, `mmap` or other libc calls; freestanding page size is 4 KiB.

Verify with `cd demos/trace && bash ./build-linux-amd64.sh && timeout 30 ./demo`
(exit 0, span table) and `cd demos/gpt-demo && bash ./build-linux-amd64.sh`
then `./demo` (usage banner, exit 1).

## Build scripts

- Run the validator first: `..\validate-demo.bat` (Windows) or
  `../validate-demo.sh` (Linux).
- Scripts are LF and executable by policy. Do not add a per-directory
  `.gitattributes` for `*.sh`; the root file covers it. The existing
  `demos/ini-config/.gitattributes` stays because it also pins an `.ini` file.
- Check after editing: `git ls-files --eol '*.sh'` has no `w/crlf`, and
  `git ls-files -s '*.sh'` shows `100755`:

  ```sh
  git ls-files --eol '*.sh' | grep 'w/crlf'    # must print nothing
  git ls-files -s '*.sh' | grep '^100644'      # must print nothing
  ```

- A CRLF build script fails with `-o: command not found` or
  `$'\r': command not found`; that is line endings, not shell syntax.

## Build outputs

- New demos: add every produced binary to the demo block in the root
  `.gitignore` (`demos/*/<name>` and `demos/*/<name>.exe`). Do not add files
  named `demo` or `demo.exe` - the block already covers them.
- Delete generated binaries and object files after a verification run, then
  confirm `git status --short` is clean.

## Multiple architecture variants

`gpt-demo` and `tests/math` ship `avx2`/`sse` build scripts beside the default
one. When you add or remove a source file, update every variant, or the
non-default script silently rots.

## This file is cached

OpenCode loads this file the first time you read something under `demos/` and
does not re-read it after an edit. Restart the session if you need new guidance
to take effect.
