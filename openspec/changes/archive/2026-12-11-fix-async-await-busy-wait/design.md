# Design

## Context

See proposal.md — Why. The await loops in `src/async/async.c` currently call
`result->poll()` continuously while the status is `ASYNC_PENDING`. The async
arch layer already exposes `arch_async_now_ms()` per platform
(`arch/async/<platform>/async.c`), so the module has an established pattern for
platform-specific primitives.

## Goals / Non-Goals

**Goals:**
- Remove the 100% CPU spin from `fun_async_await` and `fun_async_await_all`.
- Keep the first poll immediate and preserve the existing timeout/cancellation
  semantics.
- Keep `src/async/async.c` free of OS headers and `#ifdef`s.

**Non-Goals:**
- Introducing an event-loop or condition-variable-based wakeup (no poll
  functions signal completion, so there is nothing to wait on).
- Changing the `AsyncResult` API or the cancellation contract.
- Perfect deadline precision beyond the platform's sleep granularity.

## Decisions

### D1: Short spin budget, then 1 ms sleep between pending polls

A pending operation gets up to `ASYNC_POLL_SPIN_BUDGET` (8) immediate re-polls
before the loop starts sleeping 1 ms between polls. The bounded spin matters
because several in-tree poll implementations are step machines that yield
`ASYNC_PENDING` a few times even when they could finish right away: the
Windows mmap file-read poll yields at three points
(`arch/file/windows-amd64/fileReadMmap.c`), so a 23-byte read measured ~47 ms
with a sleep on every pending poll and ~0.5 ms with the spin budget. Long
waits still converge to one poll per sleep interval, so the CPU goal is met.

1 ms is the sleep interval because it is the smallest value that keeps polling
cheap without an API change. On Windows, `Sleep(1)` rounds up to the ~15.6 ms
timer tick in practice, so pending waits poll ~64 times/s there; on Linux the
raw `nanosleep` is accurate to about 1 ms.

Alternatives considered:
- **Sleep on every pending poll.** Simplest, but regresses multi-step poll
  implementations (file reads, TLS handshake steps) by a full timer tick each.
- **Exponential backoff (1, 2, 4, … capped).** Adds less CPU for long waits,
  but delays later steps of state machines by up to the cap.
- **Zero-time yield (`SwitchToThread` / `sched_yield`).** Does not reduce CPU
  enough on a single-runnable-thread process; the OS immediately reschedules
  the same thread.
- **Condition variable / event wakeup.** Requires every poll implementation to
  signal completion from another thread; out of scope and would be a much
  larger API change.

### D2: `arch_async_sleep_ms(unsigned int ms)` in the async arch layer

Windows uses `Sleep(ms)`; Linux issues the raw `nanosleep` syscall (35), matching
the existing freestanding/raw-syscall style of `arch/async/linux-amd64/async.c`.
Declared as an `extern` in `src/async/async.c` next to `arch_async_now_ms()`, so
the module keeps its no-OS-headers rule. Using a distinct name from the
time-source function keeps the async arch surface small and explicit.

### D3: First poll before any sleep, deadline checked before sleeping

The loop keeps its current shape: poll, check the deadline, then either consume
the spin budget or sleep. Operations that complete on the first poll take
exactly the same path and time as before, and multi-step operations that finish
within the budget incur no sleep. Because the deadline check precedes the
sleep, an expired await cannot hang. Both the deadline clock and the sleep are
tick-quantized, so the return can fall up to one tick before or after the
requested deadline (Windows timer resolution is ~15.6 ms).

## Risks / Trade-offs

- **Windows timer granularity makes `Sleep(1)` last ~15.6 ms** → Accepted: it
  only affects waits longer than the spin budget, the deadline check runs
  before the sleep, and correctness (timeout, cancellation) is unchanged.
  Short positive timeouts can return up to a tick early or late; callers that
  need a non-blocking probe use `timeout_ms == 0`.
- **A poll function that must be driven at high frequency could progress more
  slowly** → An operation that needs more than `ASYNC_POLL_SPIN_BUDGET`
  consecutive progress polls pays one sleep interval per extra step after the
  budget is exhausted (the budget is one-shot per await, not refilled by
  progress). In-tree poll implementations need at most 3-4 setup polls before
  waiting on an external event, so the budget covers all of them; a future
  step-machine poll that needs more must either finish within the budget or
  accept the backoff.
- **The constants are baked into the core** → Both are single named constants
  in `src/async/async.c`, easy to tune later without an API change.