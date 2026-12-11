# Tasks

## 1. Arch sleep primitive

- [x] 1.1 Implement `void arch_async_sleep_ms(unsigned int ms)` in
  `arch/async/windows-amd64/async.c` (`Sleep`) and
  `arch/async/linux-amd64/async.c` (raw `nanosleep` syscall 35); no new source
  files, so existing build scripts keep working
- [x] 1.2 Declare `extern void arch_async_sleep_ms(unsigned int ms);` in
  `src/async/async.c` alongside `arch_async_now_ms()`; verify the file still
  has no OS headers or platform guards

## 2. Await loop backoff

- [x] 2.1 Add `ASYNC_POLL_SPIN_BUDGET` (8 polls) and `ASYNC_POLL_SLEEP_MS`
  (1 ms); consume the spin budget first, then sleep between polls in
  `fun_async_await`, keeping the first poll and the deadline check before any
  sleep
- [x] 2.2 Apply the same backoff to the `fun_async_await_all` loop, without
  changing the `timeout_ms == 0` single-pass path or the cancellation behavior
- [x] 2.3 Update the contract comment in
  `include/fundamental/async/async.h` to state that a pending await spins a
  bounded number of times then sleeps between polls (with the platform sleep
  granularity caveat); document the behavior in the `fundamental-async` skill
- [x] 2.4 Linux `nanosleep` retry passes a `rem` buffer and resumes with the
  remaining time on `EINTR` instead of restarting the full interval (a
  repeating signal could otherwise stretch or hang the sleep)

## 3. Tests (tests/async)

- [x] 3.1 Add a poll-counting always-pending case: awaiting with a 50 ms
  deadline invokes the poll function far fewer than the old spin (assert a
  bounded count such as `>= 2 && <= 200`) and still reports
  `ERROR_CODE_ASYNC_TIMEOUT`
- [x] 3.2 Add an immediate-completion case asserting exactly one poll (no
  sleep-induced extra poll, no latency regression)
- [x] 3.3 Add an `await_all` poll-budget case with two always-pending results
  and a positive deadline
- [x] 3.4 Add a deadline-bound case: a 50 ms pending await returns after at
  least 40 ms and within 250 ms (allows the Windows ~15.6 ms timer tick) with
  `ERROR_CODE_ASYNC_TIMEOUT`; add `arch/timing` to both async build scripts for
  the measurement
- [x] 3.5 Keep all existing timeout/cancellation tests green; add
  `fun_console_flush()` at the end of `main` and verify the suite passes on
  Windows and Linux
- [x] 3.6 Add a multi-step case: a poll that yields pending three times then
  completes takes exactly 4 polls and under 20 ms (no sleep inside the spin
  budget)

## 4. Verification

- [x] 4.1 Build and run `tests/async` on Windows and Linux (build scripts
  updated for timing, plus the console/string sources the Linux script was
  missing at HEAD; the suite now counts failures and returns nonzero); run
  `tests/network` and `tests/http` on both platforms since they await network
  operations
- [x] 4.2 Run the broader Windows test runner and confirm no new failures
  beyond the documented pre-existing `tests/file_exists` fixture failures.
  Verified: `run-tests-windows-amd64.bat` completed all suites with only the
  two known `fun_directory_exists: existing directory` /
  `fun_path_exists: existing directory` fixture assertions failing (fixed in
  the separate `fix-file-exists-test-fixtures` change); async, network, http,
  tls, crypto, bignumber and every other suite passed
- [x] 4.3 Style gate: added lines use tabs and stay within 80 columns;
  `git diff --check` is clean; no whole-repo formatter run (repo is not
  formatter-clean at HEAD)
- [x] 4.4 Warning gate: `tests/async` builds and runs clean with
  `-Wall -Wextra -Werror` on Windows and Linux
- [x] 4.5 CPU check: a 6 s pending await measures 0.0000 CPU-seconds over a
  2 s sample window (the pre-fix loop measured 1.9688 CPU-seconds over the same
  window)
- [x] 4.6 Multi-step check: an 8-poll operation completes in 0 µs with the
  yield-then-complete probe on Windows and Linux (per-poll sleeping measured a
  ~15.6 ms tick per step on Windows, and a 23-byte file read regressed from
  ~0.5 ms to ~47 ms before the spin budget)
- [x] 4.7 Review follow-up: delta spec restates the positive-deadline
  requirement with the sleep/timer granularity tolerance, the bounded-rate
  scenario excludes the final cancellation poll, and the design rationale no
  longer claims ~1000 polls/s on Windows

## Workflow follow-up

- Re-vendor into `../fundamental-cli` (remove stale vendored files) and run its
  Windows and Linux smoke tests before pushing.
- Archive the change with `openspec archive` once review requirements are
  satisfied.