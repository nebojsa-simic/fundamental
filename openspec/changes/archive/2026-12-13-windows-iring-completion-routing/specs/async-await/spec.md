# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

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