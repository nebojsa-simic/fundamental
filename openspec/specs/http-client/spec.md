# http-client Specification

## Purpose

An HTTP/1.1 GET client that downloads a response body over plain HTTP or
HTTPS into a caller-provided buffer, reporting the status code and body
length.

## Requirements

### Requirement: Perform HTTP GET request
The system SHALL perform an HTTP/1.1 GET request to a caller-supplied target
(hostname, resolved address, port, and path) over either plain HTTP or HTTPS,
returning an `AsyncResult` that completes when the response body has been read
or an error occurs.

#### Scenario: GET over plain HTTP
- **WHEN** `fun_http_get` targets an HTTP server with a valid path
- **THEN** the request is sent and the response body is returned to the caller

#### Scenario: GET over HTTPS
- **WHEN** `fun_http_get` is configured with `use_tls` and a TLS server
- **THEN** a TLS handshake is performed and the response body is returned

### Requirement: Report status code and body length
The system SHALL report the HTTP status code and the response body length
(number of bytes written to the caller's buffer) on completion.

#### Scenario: Status and length reported
- **WHEN** a server returns "200 OK" with a 64-byte body
- **THEN** the result reports status code 200 and body length 64

### Requirement: Caller-provided body buffer with truncation
The system SHALL write the response body into a caller-provided buffer and,
when the body exceeds the buffer capacity, SHALL truncate the body and report
that truncation occurred.

#### Scenario: Body fits in buffer
- **WHEN** a 100-byte body is received into a 1024-byte buffer
- **THEN** the full body is written and no truncation is reported

#### Scenario: Body exceeds buffer
- **WHEN** a 2048-byte body is received into a 512-byte buffer
- **THEN** 512 bytes are written and truncation is reported

### Requirement: Parse Content-Length
The system SHALL honour a `Content-Length` response header to read a known-size
body.

#### Scenario: Content-Length body
- **WHEN** a response carries `Content-Length: 16`
- **THEN** exactly 16 body bytes are read and reported as the body length

### Requirement: Parse chunked transfer encoding
The system SHALL decode a `Transfer-Encoding: chunked` response body.

#### Scenario: Chunked body
- **WHEN** a response uses chunked transfer encoding with multiple chunks
- **THEN** the decoded body bytes are written to the caller's buffer and the
  body length equals the sum of the chunk sizes

### Requirement: Follow redirects
The system SHALL automatically follow HTTP redirects with status codes 301,
302, 307, and 308, using the `Location` header, up to a bounded number of
redirects.

#### Scenario: Redirect followed
- **WHEN** a server responds with 302 and a `Location` header to a second
  resource
- **THEN** the request is reissued and the final response body is returned

#### Scenario: Redirect limit exceeded
- **WHEN** a server redirects more than the configured maximum
- **THEN** the operation completes with an error

### Requirement: Default and custom headers
The system SHALL send a default `User-Agent` header and SHALL allow callers to
supply additional headers.

#### Scenario: Default User-Agent sent
- **WHEN** no `User-Agent` is supplied by the caller
- **THEN** the request includes a default `User-Agent` header

#### Scenario: Custom headers sent
- **WHEN** the caller supplies custom headers
- **THEN** those headers are included in the request

### Requirement: Connect and read timeouts
The system SHALL support configurable connect and read timeouts through the
existing async await timeout mechanism.

#### Scenario: Timeout reported
- **WHEN** the request does not complete within the caller's timeout
- **THEN** the `AsyncResult` status is `ASYNC_ERROR` with a timeout error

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
