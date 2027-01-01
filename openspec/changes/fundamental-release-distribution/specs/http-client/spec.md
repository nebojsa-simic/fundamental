# Spec Delta

## MODIFIED Requirements

### Requirement: Follow redirects
The system SHALL follow 301, 302, 307, and 308 responses with `Location` up to `HTTP_MAX_REDIRECTS` hops: `/`-relative references; same-host same-scheme absolute references (host/scheme compared case-insensitively), including same-host `http://` from plain HTTP; and absolute `https://` targets that are cross-host or upgrade HTTP to HTTPS, re-resolving DNS and updating SNI/certificate validation/Host. Downgrade, cross-host `http://`, invalid `Location`, DNS failure, and limit exhaustion fail.

#### Scenario: Redirect followed
- **WHEN** a server responds with 302 and a `Location` header to a second resource
- **THEN** the request is reissued and the final response body is returned

#### Scenario: Redirect statuses 301, 307, and 308 followed
- **WHEN** a server responds with 301, 307, or 308 and a `Location` header to a second resource
- **THEN** the request is reissued and the final response body is returned

#### Scenario: Same-host absolute redirect followed
- **WHEN** a server responds with 302 and a `Location` naming the same host and scheme (compared case-insensitively) with a new path, with or without an explicit port (a valid port is syntax-validated but ignored)
- **THEN** the request is reissued to the same host, the current port, and the current scheme with the new path without resolving DNS again, the Host header keeps the current host and port, and the final response body is returned

#### Scenario: Mixed-case same host comparison is case-insensitive
- **WHEN** an HTTPS server at `same.example` responds with 302 and a `Location` of `https://SAME.example/path`, and the request supplied `extra_headers`
- **THEN** the request is reissued to the current address, port, and scheme with path `/path` without resolving DNS, the Host header and TLS hostname stay `same.example`, extra headers are still sent, and the final response body is returned

#### Scenario: Uppercase HTTP scheme same-host redirect followed
- **WHEN** a plain HTTP server at `same.example` responds with 302 and a `Location` of `HTTP://SAME.example/path`
- **THEN** the scheme is matched case-insensitively to the current plain HTTP scheme and the request is reissued to the current host and port with path `/path` without resolving DNS, and the final response body is returned

#### Scenario: Uppercase HTTPS scheme accepted
- **WHEN** an HTTPS server responds with 302 and a `Location` of `HTTPS://other.example/path`
- **THEN** the scheme is treated as `https`, the client resolves `other.example` on port 443, connects with TLS using `other.example` for SNI and certificate validation, sends the request with Host `other.example`, and returns the final response body

#### Scenario: Cross-host Location host case preserved
- **WHEN** an HTTPS server responds with 302 and a `Location` of `https://Other.Example/path`
- **THEN** the client resolves `Other.Example` on port 443, connects with TLS using `Other.Example` for SNI and certificate validation, sends the request with Host `Other.Example` as written in the `Location`, and returns the final response body

#### Scenario: Empty path after authority normalized to slash
- **WHEN** an HTTPS server responds with 302 and a `Location` of `https://other.example`
- **THEN** the client resolves `other.example` on port 443, sends the request with Host `other.example` and path `/`, and returns the final response body

#### Scenario: Explicit default port omitted from Host header
- **WHEN** an HTTPS server responds with 302 and a `Location` of `https://other.example:443/path`
- **THEN** the client resolves `other.example` on port 443, sends the request with Host `other.example` (omitting `:443`) and path `/path`, and returns the final response body

#### Scenario: Protocol-relative Location treated as path
- **WHEN** a server responds with 302 and a `Location` value `//other.example/path`
- **THEN** the value is treated as a path, the request is reissued to the current host, port, and scheme with path `//other.example/path` without resolving DNS for `other.example`, and the final response body is returned

#### Scenario: Non-redirect 3xx response returned
- **WHEN** a server responds with 300, 303, or 304, even with a `Location` header (including an empty or malformed value)
- **THEN** the response is returned as the final response without following or validating the `Location`

#### Scenario: Redirect status without Location returned
- **WHEN** a server responds with 301, 302, 307, or 308 with no `Location` header (absent, not present-but-empty)
- **THEN** the response is returned as the final response

#### Scenario: Redirect status without Location at redirect limit returned final
- **WHEN** a 301, 302, 307, or 308 response with no `Location` header arrives when `HTTP_MAX_REDIRECTS` hops have already been followed
- **THEN** the response is returned as the final response, not an error

#### Scenario: Redirect limit exceeded
- **WHEN** a 301, 302, 307, or 308 response carrying a `Location` header arrives when `HTTP_MAX_REDIRECTS` hops have already been followed
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_TLS_PROTOCOL_ERROR`

#### Scenario: Cross-host HTTPS redirect followed
- **WHEN** an HTTPS server responds with 302 and a `Location` header naming `https://other.example/path`
- **THEN** the client resolves `other.example` on port 443, connects with TLS using `other.example` for SNI and certificate validation, sends the request with Host `other.example`, and returns the final response body

#### Scenario: Cross-host HTTPS redirect to non-default port
- **WHEN** an HTTPS server responds with 302 and a `Location` header naming `https://other.example:8443/path`
- **THEN** the client resolves `other.example` on port 8443, connects with TLS using `other.example` for SNI and certificate validation, sends the request with Host `other.example:8443`, and returns the final response body

#### Scenario: Cross-host redirect preserves query string
- **WHEN** an HTTPS server responds with 302 and a `Location` header naming `https://other.example/releases/file.tar.gz?sig=abc&expires=123`
- **THEN** the request sent to `other.example` uses path `/releases/file.tar.gz?sig=abc&expires=123`, and the final response body is returned

#### Scenario: Leading query after authority normalized
- **WHEN** a redirect `Location` is `https://other.example?sig=abc`
- **THEN** the request sent to `other.example` uses path `/?sig=abc`, and the final response body is returned

#### Scenario: HTTP to HTTPS same-host redirect followed
- **WHEN** a plain HTTP server responds with 302 and a `Location` header naming `https://same.example/path`
- **THEN** the client resolves `same.example` on port 443, connects with TLS using `same.example` for SNI and certificate validation, sends the request with Host `same.example` and path `/path`, and returns the final response body

#### Scenario: HTTP to HTTPS cross-host redirect followed
- **WHEN** a plain HTTP server responds with 302 and a `Location` header naming `https://other.example/path`
- **THEN** the client resolves `other.example` on port 443, connects with TLS using `other.example` for SNI and certificate validation, sends the request with Host `other.example` and path `/path`, and returns the final response body

#### Scenario: Cross-host plain HTTP redirect rejected
- **WHEN** a plain HTTP request receives a 302 response with `Location` naming `http://other.example/path` (a different host)
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_TLS_PROTOCOL_ERROR`, makes no DNS query, and opens no second connection or request

#### Scenario: Cross-host redirect DNS failure
- **WHEN** a cross-host redirect target hostname cannot be resolved
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_DNS_RESOLVE_FAILED`

#### Scenario: HTTPS to HTTP downgrade rejected
- **WHEN** an HTTPS request receives a redirect whose `Location` is a plain `http://` URL (same or different host)
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_TLS_PROTOCOL_ERROR`, and makes no DNS query or request to the plain HTTP target

## ADDED Requirements

### Requirement: Redirect Location validation and limits
`Location` validation SHALL apply only to 301/302/307/308 responses carrying `Location`, before DNS or request rebuild; on 300/303/304 it is ignored and returned final. Present-but-empty or OWS-only `Location` is malformed; absent `Location` is not a redirect. `#` is rejected anywhere, `@`/`[`/`]` rejected only in the authority, path/query must be visible ASCII `0x21..0x7E`, hosts `[A-Za-z0-9.-]` 1..255 bytes, path at most 2047 bytes. Rejections fail with `ERROR_CODE_TLS_PROTOCOL_ERROR`.

#### Scenario: Empty redirect Location rejected
- **WHEN** a redirect response carries a `Location` header whose value is empty or contains only optional whitespace
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_TLS_PROTOCOL_ERROR`, makes no DNS query, and sends no request to the target

#### Scenario: Malformed redirect Location rejected
- **WHEN** a redirect response carries a `Location` value containing a `#` fragment anywhere, an `@`, `[`, or `]` in the authority (userinfo or bracketed IPv6 literal), an unsupported scheme, or a relative form not beginning with `/`, or has a host that is empty or contains characters outside `[A-Za-z0-9.-]`, or a port that is not 1..5 decimal digits forming 1..65535
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_TLS_PROTOCOL_ERROR` without making a DNS query or sending a request to the target

#### Scenario: At sign and brackets allowed in path and query
- **WHEN** an HTTPS server responds with 302 and a `Location` of `https://other.example/releases/a@b/[c]?email=a@b`
- **THEN** the redirect is followed with path `/releases/a@b/[c]?email=a@b` sent to `other.example`, and the final response body is returned

#### Scenario: Space and control bytes in path or query rejected
- **WHEN** a redirect `Location` (an absolute target or a `/`-relative value) has a space (0x20), a control byte, DEL (0x7F), or a non-ASCII byte (above 0x7E) in its path or query
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_TLS_PROTOCOL_ERROR`, makes no DNS query, and sends no request to the target

#### Scenario: Non-redirect 3xx with empty or malformed Location returned final
- **WHEN** a server responds with 304 and an empty `Location: ` value, or 300 or 303 with a malformed `Location` value
- **THEN** the response is returned as the final response without validating or following the `Location`, and no DNS query or request is made

#### Scenario: Overlong redirect Location rejected
- **WHEN** a redirect response carries a `Location` whose host exceeds 255 bytes or whose path exceeds 2047 bytes (2048 bytes including the terminating NUL)
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_TLS_PROTOCOL_ERROR` without making a DNS query or sending a request to the target

#### Scenario: Boundary host and path lengths accepted
- **WHEN** a redirect response carries a `Location` with a 255-byte host and a 2047-byte path (including any query string)
- **THEN** the redirect is followed and the final response body is returned

### Requirement: Redirect header forwarding policy
Caller-supplied `extra_headers` SHALL be sent only while the request target stays on the original host and scheme. The first redirect that changes host or scheme SHALL clear them permanently so they are omitted from that request and from all subsequent hops.

#### Scenario: Extra headers sent while target stays on original host and scheme
- **WHEN** a request supplies `extra_headers` and redirects stay on the original host and scheme (relative or same-host same-scheme absolute redirects, including case-insensitive same-host names)
- **THEN** the extra headers are sent on the original request and on each such redirected request

#### Scenario: Extra headers omitted after cross-host or scheme-change redirect
- **WHEN** a request supplies `extra_headers` and a redirect changes the host or scheme (cross-host HTTPS or HTTP-to-HTTPS)
- **THEN** the extra headers are omitted from the request to the new target and from all subsequent redirected requests

### Requirement: Initial HTTP request target validation
`fun_http_get` SHALL validate the caller-supplied initial target before allocating state or connecting. NULL `req` or `out` SHALL return `ERROR_CODE_NULL_POINTER`. NULL, empty, or longer-than-255-byte `req->host`, and a `req->path` that is empty or 2048 bytes or more, SHALL be rejected immediately with `ASYNC_ERROR` and `ERROR_CODE_INVALID_ARGUMENT`, never truncated and with no connection attempted. A NULL `req->path` SHALL be treated as `/`.

#### Scenario: Invalid initial host rejected
- **WHEN** a GET request is started with a NULL, empty, or longer-than-255-byte `req->host`
- **THEN** the result is immediately `ASYNC_ERROR` with error code `ERROR_CODE_INVALID_ARGUMENT`, and no connection is attempted

#### Scenario: Overlong initial path rejected
- **WHEN** a GET request is started with a `req->path` of 2048 bytes or more
- **THEN** the result is immediately `ASYNC_ERROR` with error code `ERROR_CODE_INVALID_ARGUMENT`, the path is not truncated, and no connection is attempted

#### Scenario: Empty initial path rejected
- **WHEN** a GET request is started with an empty-string `req->path` (`""`)
- **THEN** the result is immediately `ASYNC_ERROR` with error code `ERROR_CODE_INVALID_ARGUMENT`, and no connection is attempted

#### Scenario: Maximum initial path accepted
- **WHEN** a GET request is started with a valid host and a 2047-byte `req->path`
- **THEN** the request is sent with that path unmodified and completes normally

#### Scenario: Null initial path defaults to slash
- **WHEN** a GET request is started with a NULL `req->path`
- **THEN** the request is sent with path `/`

#### Scenario: NULL request or output pointer rejected
- **WHEN** a GET request is started with a NULL `req` or a NULL `out`
- **THEN** the result is immediately `ASYNC_ERROR` with error code `ERROR_CODE_NULL_POINTER`

### Requirement: Response header block size limit
A response header block exceeding `HTTP_MAX_HEADER_BYTES` SHALL fail through the existing header-buffer limit path with `ERROR_CODE_BUFFER_TOO_SMALL`, before any redirect `Location` validation.

#### Scenario: Header block exceeding header limit keeps buffer error
- **WHEN** a response header block exceeds `HTTP_MAX_HEADER_BYTES`
- **THEN** the operation completes with `ASYNC_ERROR` and error code `ERROR_CODE_BUFFER_TOO_SMALL` through the existing header-buffer limit path, not the redirect malformed-Location error
