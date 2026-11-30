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
