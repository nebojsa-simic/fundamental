# Spec Delta

## ADDED Requirements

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