## Purpose
Platform-specific primitives for the async module: a monotonic millisecond
clock and a millisecond sleep, keeping OS-specific code in `arch/async/` and
out of `src/async/`.

## Requirements

### Requirement: Arch layer provides monotonic millisecond clock
Each platform arch implementation SHALL provide `arch_async_now_ms()` returning the current monotonic time in milliseconds as an `unsigned long long`. The `src/async/async.c` module SHALL call this function for all timeout calculations and SHALL NOT contain any `#ifdef` platform guards or OS-specific includes.

#### Scenario: Windows implementation returns tick count
- **WHEN** `arch_async_now_ms()` is called on a Windows AMD64 build
- **THEN** it returns `(unsigned long long)GetTickCount64()`

#### Scenario: Linux implementation returns clock_gettime result
- **WHEN** `arch_async_now_ms()` is called on a Linux AMD64 build
- **THEN** it returns `tv_sec * 1000 + tv_nsec / 1000000` from `clock_gettime(CLOCK_MONOTONIC)`

#### Scenario: src/async/async.c contains no platform guards
- **WHEN** `src/async/async.c` is inspected
- **THEN** it contains no `#ifdef _WIN32`, no `<windows.h>`, no `<time.h>` includes

### Requirement: Arch layer provides millisecond sleep

Each platform arch implementation SHALL provide `arch_async_sleep_ms()` that
suspends the calling thread for approximately the requested number of
milliseconds, so `src/async/async.c` can back off between polls without
OS-specific includes or platform guards. Requests below the platform timer
resolution may complete up to one tick early; a signal-interrupted sleep resumes
for the remaining time.

#### Scenario: Windows implementation sleeps
- **WHEN** `arch_async_sleep_ms(ms)` is called on a Windows AMD64 build
- **THEN** the calling thread sleeps for `ms` milliseconds via `Sleep()`

#### Scenario: Linux implementation sleeps
- **WHEN** `arch_async_sleep_ms(ms)` is called on a Linux AMD64 build
- **THEN** the calling thread sleeps for `ms` milliseconds via the raw
  `nanosleep` syscall
