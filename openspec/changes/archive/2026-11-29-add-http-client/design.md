# Design

## Context

See proposal.md — Why. The library provides `network` (async TCP, pooled,
with TLS via `fun_network_tls_connect`/`fun_network_tls_upgrade`) and `tls`
(TLS 1.2 client). All I/O is async via `AsyncResult`; memory is
caller-allocated; the library is freestanding (no C stdlib).

## Goals / Non-Goals

**Goals:**
- One async `fun_http_get` covering plain HTTP and HTTPS.
- Streaming-free: the whole response is accumulated into a caller buffer.
- Redirect following bounded and handled without recursion.

**Non-Goals:**
- DNS resolution (caller passes a resolved `NetworkAddress`).
- Request bodies, methods other than GET, HTTP/2+, keep-alive, cookies,
  decompression, proxies.

## Decisions

### Async state machine
`fun_http_get` returns an `AsyncResult` whose poll function advances a
resumable state machine: connect → send request → read status line → read
headers → (redirect? loop) → read body → complete. State is stored in a
heap-allocated `HttpState` owned by the `AsyncResult.state`; it is freed when
the result completes or is aborted.

### Response buffering
Because `network` exposes only `receive_exact`, the client reads the header
block byte range exactly (`\r\n\r\n` terminator) and the body by exact lengths
(`Content-Length`) or chunk sizes. A small staging buffer accumulates header
lines. Body bytes go straight to the caller buffer, stopping (and marking
`truncated`) when capacity is reached while continuing to drain the stream so
the connection is left consistent.

### Redirects
301/302/307/308 trigger re-issue using the `Location` header. Only relative
paths and same-host absolute URLs are followed (no DNS). A counter bounds the
loop at `HTTP_MAX_REDIRECTS`.

### Timeouts
No new timer machinery: the caller passes `timeout_ms` to `fun_async_await`;
the poll function relies on the non-blocking connect/send/recv primitives so a
deadline is naturally enforced by the existing await timeout handling.

## Risks / Trade-offs

- [Large bodies without `Content-Length`/chunked] → read-until-close; drains
  until the server closes the connection.
- [Truncation must still drain] → continues reading and discarding so the
  reported `total_body_length` is accurate and the connection is left usable.
- [Header block size] → bounded by `HTTP_MAX_HEADER_BYTES`; exceeding it is an
  error.
- [Redirect host changes] → unsupported (no DNS); returned as an error.
