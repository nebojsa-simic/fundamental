# Tasks

## 1. HTTP module scaffolding

- [x] 1.1 Add `include/fundamental/http/http.h` with `HttpGet`, `HttpResponse`,
  and `fun_http_get` declarations; verify it compiles with `-nostdlib
  -ffreestanding -I include -c` on a trivial TU
- [x] 1.2 Create `src/http/` and stub `http.c`; verify `gcc -c` succeeds

## 2. Request construction

- [x] 2.1 Build the GET request line, `Host`, `User-Agent` (default or custom),
  and caller headers; verify via `tests/http` assertion on captured bytes
- [x] 2.2 Wire `use_tls` to select `fun_network_tls_connect` vs
  `fun_network_tcp_connect`; verify a plain-HTTP round trip in `tests/http`

## 3. Response parsing

- [x] 3.1 Read and parse the status line (code + reason); verify status code
  reporting in `tests/http`
- [x] 3.2 Read the header block up to `\r\n\r\n`; verify header terminator
  handling in `tests/http`
- [x] 3.3 Parse `Content-Length` and read a known-size body; verify exact byte
  count in `tests/http`
- [x] 3.4 Decode `Transfer-Encoding: chunked`; verify multi-chunk decode in
  `tests/http`

## 4. Body buffering and redirects

- [x] 4.1 Write body into the caller buffer with truncation reporting; verify a
  too-small buffer reports truncation in `tests/http`
- [x] 4.2 Follow 301/302/307/308 redirects (bounded); verify a redirect chain
  is followed in `tests/http`

## 5. Build and integration

- [x] 5.1 Add `tests/http/build-windows-amd64.bat` and
  `build-linux-amd64.sh` listing all needed sources; verify the Windows test
  binary builds and runs green
- [x] 5.2 Verify plain-HTTP and HTTPS GET against a local server (Python
  http.server and `openssl s_server` respectively) complete successfully

## Workflow follow-up

- Archive the change after review and QA gates pass.
