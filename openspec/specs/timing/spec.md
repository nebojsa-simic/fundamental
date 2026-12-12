# timing Specification

## Purpose
Monotonic nanosecond clock for high-resolution timing measurements.

## Requirements

### Requirement: Monotonic nanosecond clock

The system SHALL provide `fun_timing_now_ns()` that returns a `uint64_t` of nanoseconds from a monotonic clock. The function SHALL NOT require initialization. The clock SHALL be monotonic (never decrease between successive calls on the same thread), except that a failed clock read SHALL return 0. The value SHALL be suitable for measuring elapsed time as the difference between two calls.

#### Scenario: Monotonic property

- **WHEN** `fun_timing_now_ns()` is called twice in succession on the same thread
- **THEN** the second return value SHALL be greater than or equal to the first

#### Scenario: Platform-independent header

- **WHEN** `include/fundamental/timing/timing.h` is included on any supported platform
- **THEN** the `fun_timing_now_ns` function SHALL be declared and usable after linking the platform-specific arch source

### Requirement: Windows implementation uses QueryPerformanceCounter

On Windows-amd64, `fun_timing_now_ns` SHALL use `QueryPerformanceCounter` and `QueryPerformanceFrequency`. The frequency SHALL be cached on first call.

#### Scenario: Returns positive value on Windows

- **WHEN** `fun_timing_now_ns()` is called on Windows-amd64
- **THEN** the return value SHALL be greater than 0

### Requirement: Linux implementation uses clock_gettime

On Linux-amd64, `fun_timing_now_ns` SHALL use `clock_gettime(CLOCK_MONOTONIC, ...)`
reached through the kernel syscall interface rather than a libc function, so
the unit links into a `-nostdlib -ffreestanding` binary. No initialization or
caching SHALL be required. If the syscall fails, the function SHALL return 0.

#### Scenario: Returns positive value on Linux

- **WHEN** `fun_timing_now_ns()` is called on Linux-amd64 and the clock is
  readable
- **THEN** the return value SHALL be greater than 0

#### Scenario: Links without libc

- **WHEN** a Linux-amd64 binary is linked with `-nostdlib` and the timing arch
  unit
- **THEN** the link SHALL succeed with no undefined reference to
  `clock_gettime`

### Requirement: Wall-clock epoch seconds

`fun_timing_now_unix()` - already declared in `timing.h` - SHALL return the
current wall-clock time as seconds since the Unix epoch (1970-01-01 UTC) on
every supported platform. On Linux-amd64 it SHALL read `CLOCK_REALTIME`
through the same syscall interface, SHALL be usable in a
`-nostdlib -ffreestanding` build, and SHALL return 0 when the clock cannot be
read. The Windows implementation keeps its existing
`GetSystemTimeAsFileTime` source.

#### Scenario: Returns current epoch seconds

- **WHEN** `fun_timing_now_unix()` is called
- **THEN** the return value SHALL be within one day of the system's current
  UTC time in seconds since the Unix epoch
