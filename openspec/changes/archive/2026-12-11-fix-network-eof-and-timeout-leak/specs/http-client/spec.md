# Spec Delta

## ADDED Requirements

### Requirement: Empty header block terminates the response head

After the status line, a blank line (CRLF) SHALL terminate the response head,
so a response whose head contains no header fields is parsed with the body
starting immediately after the blank line.

#### Scenario: Response with no header fields

- **WHEN** a server responds with `HTTP/1.1 200 OK` followed by a blank line
  and a body, with no header fields
- **THEN** the GET reports status code 200 and the body written to the
  caller's buffer starts at the first byte after the blank line

### Requirement: Close-delimited body completes only on clean close

For a response that carries neither `Content-Length` nor chunked transfer
encoding, the GET SHALL complete successfully when the peer closes the
connection gracefully after (or while) streaming the body. If the connection
terminates with a hard receive error instead, the GET SHALL fail with that
error rather than report a partial body as success. A TLS alert record
received during the body read is treated as a close for this purpose.

#### Scenario: Close-delimited body ends with graceful close

- **WHEN** a server streams a body with no `Content-Length` and closes the
  connection gracefully
- **THEN** the GET completes with `ASYNC_COMPLETED` and the bytes received
  before the close are reported as the body

#### Scenario: Close-delimited body interrupted by hard error

- **WHEN** a server streams a body with no `Content-Length` and then aborts the
  connection with a reset before the client finishes reading
- **THEN** the GET completes with `ASYNC_ERROR` and error code
  `ERROR_CODE_NETWORK_RECEIVE_FAILED`

### Requirement: Peer close during sized body fails with network closed

When the peer closes the connection gracefully while a `Content-Length` or
chunked body is still incomplete, the GET SHALL fail with
`ERROR_CODE_NETWORK_CLOSED` rather than `ERROR_CODE_NETWORK_RECEIVE_FAILED`.

#### Scenario: Content-Length body cut short by graceful close

- **WHEN** a server declares `Content-Length` larger than the bytes it sends
  and then closes the connection gracefully
- **THEN** the GET completes with `ASYNC_ERROR` and error code
  `ERROR_CODE_NETWORK_CLOSED`

### Requirement: Timed-out GET releases its state and connection

When a GET is abandoned by an await timeout while still pending, the
cancellation SHALL free the request state and release the underlying
connection, so that subsequent GET operations in the same process are not
starved by the abandoned request.

#### Scenario: Repeated timed-out GETs do not exhaust resources

- **WHEN** more GET operations than the connection pool holds are started
  against a server that never responds, each awaited with a short deadline
  that expires
- **THEN** every operation reports `ASYNC_TIMEOUT`, and a subsequent GET
  against a responsive server completes successfully
