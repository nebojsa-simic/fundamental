# Async Await Specification
## Purpose
Defines the contract for the `fun_async_await` and `fun_async_await_all` timeout parameter and return type.

## Requirements

### Requirement: Await has a timeout parameter
`fun_async_await` and `fun_async_await_all` SHALL accept a `timeout_ms` parameter controlling the maximum wait duration.

#### Scenario: Negative one means block indefinitely
- **WHEN** `fun_async_await` is called with `timeout_ms = -1`
- **THEN** the function SHALL not return until the operation reaches `ASYNC_COMPLETED` or `ASYNC_ERROR`

#### Scenario: Zero means poll once and return
- **WHEN** `fun_async_await` is called with `timeout_ms = 0`
- **THEN** the function SHALL call `poll` exactly once and return immediately when the operation reaches a terminal state, and when the operation is still pending it SHALL mark the result `ASYNC_ERROR` with `ERROR_CODE_ASYNC_TIMEOUT` and perform the same single cancellation poll as an expired positive deadline

#### Scenario: Positive value is a deadline in milliseconds
- **WHEN** `fun_async_await` is called with `timeout_ms = N` where N > 0
- **THEN** the function SHALL return within one platform timer tick of N
  milliseconds from the call: both the deadline clock and the sleep interval are
  tick-quantized, so the return may fall up to one tick before or after N
  (Windows ticks are ~15.6 ms)

### Requirement: Await returns CanReturnError(void)
`fun_async_await` and `fun_async_await_all` SHALL return `CanReturnError(void)` so timeout and other terminal errors propagate to the caller.

#### Scenario: Successful completion returns no error
- **WHEN** `fun_async_await` returns and the operation status is `ASYNC_COMPLETED`
- **THEN** the returned `voidResult` SHALL have `error.code == ERROR_CODE_NO_ERROR`

#### Scenario: Timeout returns error
- **WHEN** `fun_async_await` times out
- **THEN** the returned `voidResult` SHALL have `error.code == ERROR_CODE_ASYNC_TIMEOUT`

#### Scenario: Operation error propagates
- **WHEN** the operation's `poll` sets `status` to `ASYNC_ERROR`
- **THEN** `fun_async_await` SHALL return that same error in the `voidResult`

### Requirement: ERROR_CODE_ASYNC_TIMEOUT is defined
The error module SHALL define `ERROR_CODE_ASYNC_TIMEOUT` for use when an await deadline expires.

#### Scenario: Timeout error code is distinct
- **WHEN** a timeout occurs during `fun_async_await`
- **THEN** `result.error.code` SHALL equal `ERROR_CODE_ASYNC_TIMEOUT` which SHALL be distinct from all other error codes

### Requirement: Await timeout cancels the pending operation

When the await deadline of `fun_async_await` or `fun_async_await_all` expires while a result is still pending, the await SHALL mark the result `ASYNC_ERROR` with `ERROR_CODE_ASYNC_TIMEOUT`, invoke the result's poll function exactly one more time so the operation can release the resources it owns, and re-assert the timeout status and error afterwards. A poll MAY defer a release that would race an in-flight transfer to a later completion drain, as the deferred-release requirement specifies.

#### Scenario: Timed-out operation releases its owned resources

- **WHEN** an operation that owns a resource (for example an established
  connection slot) is awaited with a deadline that expires while pending
- **THEN** the resource is released exactly once, by the cancellation poll or by
  the drain that observes the transfer's completion, and the await reports
  `ERROR_CODE_ASYNC_TIMEOUT`

#### Scenario: Poll function without cancellation support

- **WHEN** an operation whose poll function ignores the timeout cancellation
  marker is awaited with a deadline that expires while pending
- **THEN** the await reports `ERROR_CODE_ASYNC_TIMEOUT` and the result's
  terminal status is `ASYNC_ERROR`

#### Scenario: Operation completes between deadline and cancellation

- **WHEN** a pending operation reaches its terminal state between the deadline
  check and the final cancellation poll
- **THEN** the await reports `ERROR_CODE_ASYNC_TIMEOUT` and the operation's
  resources are released, whether through its own completion path or the
  cancellation poll

### Requirement: Await does not busy-wait while pending

While an awaited result stays `ASYNC_PENDING`, `fun_async_await` and
`fun_async_await_all` SHALL sleep between poll invocations instead of
re-polling continuously. The first poll SHALL happen immediately, before any
sleep, and a small bounded number of polls MAY be issued before the first
sleep so multi-step poll implementations complete without a timer delay.

#### Scenario: Immediate completion is not delayed
- **WHEN** an awaited operation reaches a terminal state on its first poll
- **THEN** the poll function SHALL be invoked exactly once and the await SHALL
  return without sleeping

#### Scenario: Pending wait polls at a bounded rate
- **WHEN** an always-pending operation is awaited with a positive deadline
- **THEN** the number of poll invocations SHALL be bounded by the initial spin
  budget plus one poll per sleep interval of the wait (excluding the single
  final cancellation poll), so the wait cannot consume a full CPU core

### Requirement: Cancellation may defer a release that would race an in-flight transfer

When an operation is cancelled at its await deadline and its resource cannot be released without racing an I/O transfer that may still be in flight, its poll MAY defer the release to the next completion drain. The result SHALL stop exposing the deferred state to the caller immediately, and the deferred resource SHALL be released exactly once when a completion drain observes the transfer's completion; a transfer that is never observed keeps the resource until the process ends.

#### Scenario: Cancelled operation whose transfer already completed

- **WHEN** a pending operation is cancelled at its deadline and its completion has already been queued
- **THEN** the await reports `ERROR_CODE_ASYNC_TIMEOUT` and the operation's resources are released by the cancellation poll

#### Scenario: Cancelled operation whose transfer is still in flight

- **WHEN** a pending operation is cancelled at its deadline and its transfer may still be in flight
- **THEN** the await reports `ERROR_CODE_ASYNC_TIMEOUT`
- **AND** the result no longer exposes the deferred state to the caller
- **AND** the resource is released exactly once when a completion drain observes the transfer's completion
