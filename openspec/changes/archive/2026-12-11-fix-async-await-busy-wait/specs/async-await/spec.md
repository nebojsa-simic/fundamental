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
- **THEN** the function SHALL return within one platform timer tick of N
  milliseconds from the call: both the deadline clock and the sleep interval are
  tick-quantized, so the return may fall up to one tick before or after N
  (Windows ticks are ~15.6 ms)

## ADDED Requirements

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