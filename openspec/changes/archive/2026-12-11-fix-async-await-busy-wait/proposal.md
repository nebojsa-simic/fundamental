# Proposal

## Why

`fun_async_await` and `fun_async_await_all` poll a pending operation in a tight
loop with no sleep or yield, so any wait that cannot complete immediately — a
TLS handshake, a network receive, a file read waiting on I/O — burns a full CPU
core for the entire wait (GitHub issue #6). This was observed during the
exploration for issue #4, where a 30 s TLS handshake wait pegged a core, and it
inflates battery/thermal cost on laptops and noise on CI runners.

## What Changes

- Make the await wait loop stop spinning: poll immediately, allow a short
  bounded spin for multi-step operations, then sleep between polls so a pending
  await uses a small fraction of a core.
- Add an `arch_async_sleep_ms()` millisecond sleep primitive to the async arch
  layer (Windows `Sleep`, Linux raw `nanosleep` syscall), keeping OS-specific
  code out of `src/async/async.c`.
- Keep the first poll immediate so operations that complete on the first poll
  see no latency regression.
- Check the deadline before sleeping so an expired wait cannot hang; the return
  time is tick-quantized, so it may fall up to one platform timer tick before or
  after the requested deadline (Windows ticks are ~15.6 ms).

## Capabilities

### New Capabilities

(none)

### Modified Capabilities

- `async-await`: the await wait loop MUST NOT busy-wait — it polls, then sleeps
  between polls while still pending, without delaying the first poll; return
  time is tick-quantized to the platform timer.
- `async-arch`: the async arch layer SHALL provide `arch_async_sleep_ms()`
  implemented per platform.

## Impact

- `src/async/async.c` (sleep between polls in `fun_async_await` and
  `fun_async_await_all`)
- `arch/async/windows-amd64/async.c`, `arch/async/linux-amd64/async.c`
  (new `arch_async_sleep_ms()` implementation)
- `include/fundamental/async/async.h` (document the wait behavior)
- `openspec/specs/async-arch/spec.md` (Purpose mentions the millisecond sleep;
  direct main-spec edit because OpenSpec has no Purpose delta)
- Tests: `tests/async` (poll-count budget for a pending wait, one poll for an
  immediate completion, multi-step completion within the spin budget, deadline
  bound, await_all budget); the suite now counts failures and returns nonzero
  from `main`; both `tests/async` build scripts add `arch/timing` for the
  elapsed-time test, and the Linux script also gains the console/string sources
  it was missing at HEAD
- No API change for callers; CPU usage and polling frequency drop.