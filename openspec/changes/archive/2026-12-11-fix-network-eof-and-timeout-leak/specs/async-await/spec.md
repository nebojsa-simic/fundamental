# Spec Delta

## MODIFIED Requirements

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
- **THEN** the function SHALL return no later than N milliseconds after it was called

## ADDED Requirements

### Requirement: Await timeout cancels the pending operation

When the await deadline of `fun_async_await` or `fun_async_await_all` expires
while a result is still pending, the await SHALL mark the result `ASYNC_ERROR`
with `ERROR_CODE_ASYNC_TIMEOUT`, invoke the result's poll function exactly one
more time so the operation can release the resources it owns, and re-assert the
timeout status and error afterwards.

#### Scenario: Timed-out operation releases its owned resources

- **WHEN** an operation that owns a resource (for example an established
  connection slot) is awaited with a deadline that expires while pending
- **THEN** the resource is released exactly once, and the await reports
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
