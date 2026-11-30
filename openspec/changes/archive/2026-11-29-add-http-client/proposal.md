# Proposal

## Why

The CLI tool (`fun init`) must auto-vendor the fundamental library from GitHub
Releases without shelling out to external tools. The library now has a TLS 1.2
client (see `add-tls-support`) and an async TCP transport, but no HTTP layer.
This change adds the HTTP/1.1 GET client that sits on top of them.

## What Changes

- Add an `http` module (`include/fundamental/http/http.h`, `src/http/http.c`)
  providing a single async `fun_http_get` operation.
- GET requests over plain HTTP (TCP) and HTTPS (TLS) to a caller-supplied
  resolved `NetworkAddress`, with the hostname used for the `Host` header and
  SNI.
- Report HTTP status code and response body length to the caller.
- Write the response body into a caller-provided buffer, truncating and
  reporting overflow when the body exceeds the buffer capacity.
- Parse and honour `Content-Length` and `Transfer-Encoding: chunked` bodies.
- Automatically follow 301/302/307/308 redirects (bounded).
- Send a default `User-Agent`; allow callers to supply custom headers.
- Configurable connect and read timeouts via the existing `AsyncResult` +
  `fun_async_await(..., timeout_ms)` pattern.

## Capabilities

### New Capabilities
- `http-client`: HTTP/1.1 GET client with redirects, chunked/content-length
  decoding, and caller-buffer truncation semantics.

### Modified Capabilities
<!-- none -->

## Impact

- New module `http` depending on `network`, `tls`, `string`, `memory`, `error`.
- New test directory `tests/http/` with build scripts for Windows and Linux.
- DNS resolution is explicitly out of scope: the caller resolves the hostname
  to a `NetworkAddress` and passes the hostname separately.
- Non-goals: HTTP methods other than GET, request bodies, HTTP/2+, connection
  keep-alive/pooling, cookies, response decompression, proxy support.
