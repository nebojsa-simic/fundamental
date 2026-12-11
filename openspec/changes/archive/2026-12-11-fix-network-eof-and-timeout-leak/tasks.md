# Tasks

## 1. EOF distinction (arch + consumers)

- [x] 1.1 Change `fun_network_arch_tcp_recv` in `arch/network/windows-amd64/network.c` and `arch/network/linux-amd64/network.c` to return -2 on graceful close (recv/recvfrom == 0), update the doc comment; verify with a build of `tests/network` on Windows that the suite still compiles and passes
- [x] 1.2 Map -2 to `ERROR_RESULT_NETWORK_CLOSED` in `poll_recv_exact` (replacing the dead `got == 0` branch) and in both record loops of `poll_recv_exact_tls` in `src/network/network.c`; verify with a new test in `tests/network`: local server sends partial data then closes gracefully → receive reports NETWORK_CLOSED; server aborts (SO_LINGER 0) → NETWORK_RECEIVE_FAILED
- [x] 1.3 Map -2 in `tls_hs_recv` (return 0 with `*got = 0`) so `read_record`'s existing `n == 0 && got == 0` branch reports `ERROR_RESULT_NETWORK_CLOSED`; verify with a new test in `tests/network`: server closes the TCP connection during handshake → connect fails with NETWORK_CLOSED (not 235)
- [x] 1.4 (dropped) TLS record-phase graceful-close test via recorded-flight replay: unsound because TLS 1.2 ServerKeyExchange signs client_random+server_random, so a replayed flight cannot validate against a fresh ClientHello. The record-loop -2 mapping is symmetric with the plain path (tested) and covered by the live replay in 6.3.

## 2. Timeout cancellation (async core + ops)

- [x] 2.1 Implement the final-poll cancellation in `fun_async_await` and `fun_async_await_all` (`src/async/async.c`), including the `timeout_ms == 0` pending path: on deadline, pre-mark status/error with ASYNC_TIMEOUT, invoke `result->poll(result)` once more, then re-assert the timeout status/error; update the contract comment in `include/fundamental/async/async.h`; verify with new tests in `tests/async`: cancel-aware poll releases its resource exactly once on timeout, non-aware poll still yields ASYNC_TIMEOUT, op completing at the deadline still reports timeout, and an await_all case releases each pending result
- [x] 2.2 Add cancellation to `poll_connect` and `poll_tls_handshake` in `src/network/network.c`: release the pool slot on the cancel marker only when the entry point owns it (per-slot ownership flag set by `fun_network_tcp_connect`/`fun_network_tls_connect`, cleared by `fun_network_tls_upgrade` and on success), set `result->state = NULL`, guard NULL state; the `TLS_HS_FAILED` path honors the same flag (release for a connect, destroy only the handshake state for a caller-owned upgrade); also update `pool_acquire` to reset `rx_cap`/`tls_plain_cap`/`tls_tx_cap`/`tls_keys`/`op` union contents; verify with new tests in `tests/network`: 17 connects to an unresponsive local server with short timeouts all report ASYNC_TIMEOUT and a subsequent connect to a responsive server succeeds; a failed caller-owned upgrade keeps its slot (a second connection acquired in the freed slot still works after the stale handle is closed)
- [x] 2.3 Add cancellation to `http_poll` (`src/http/http.c`): when the sub-op is pending, pre-mark `st->sub.error` with the timeout error and invoke `st->sub.poll(&st->sub)` once, then close the connection, free state, guard NULL state; verify with a new test in `tests/http`: 17 GETs to a non-responding local server with 100 ms timeouts all report ASYNC_TIMEOUT and a subsequent GET to the responsive server completes

## 3. HTTP close semantics

- [x] 3.1 Restrict the `HTTP_BODY_CLOSE` absorb path to `ERROR_CODE_NETWORK_CLOSED` in `src/http/http.c` (hard errors fail via `http_fail`); verify with new tests in `tests/http`: server streams a close-delimited body then closes gracefully → COMPLETED; server aborts mid-close-delimited-body → fails with NETWORK_RECEIVE_FAILED; Content-Length body cut short by graceful close → fails with NETWORK_CLOSED. The abort peer gives the client time to consume the response head first, so the reset lands mid-body (otherwise the failure happens before the body branch and the test does not discriminate)
- [x] 3.2 Fix head-end detection for responses with an empty header block (status phase already consumed the status line's CRLF): HEADERS phase also terminates on a leading blank line; verify with the close-delimited test in `tests/http` (response has no header fields)

## 4. P-384 fast reduction

- [x] 4.1 Add `reduce_p384` (special-form reduction for the secp384r1 prime) to `src/bignumber/bignumber.c` with a modulus-identity selector mirroring `is_p256_prime`, and wire it into `fun_bignumber_modular_multiply`; verify with new tests in `tests/bignumber`: cross-check reduce_p384 against the generic reduction on random 24-limb products (multiple seeds), the full existing bignumber suite passes, and the existing ECDSA P-384 vector tests in `tests/crypto` still pass
- [x] 4.2 Add a timing test for one ECDSA P-384 verification (< 2 s at -O0, < 100 ms at -Os) in `tests/crypto`; verify the timing test passes on Windows and Linux builds (measured: ~320-360 ms at -O0 and ~60-87 ms at -Os on Windows, Linux harness 64-74 ms at -Os, down from ~15.9 s / ~4.2-5.5 s)
- [x] 4.3 Replace the Fermat-exponentiation modular inverse with a fixed-iteration binary xgcd and make the big-number subtraction branchless (`src/bignumber/bignumber.c`), so inversion no longer costs ~0.4 s at `-Os` and the 100 ms P-384 bound holds on both platforms; keep the existing functional inverse tests green

## 5. Trust-anchor identity match

- [x] 5.1 In `fun_crypto_x509_validate_chain_at` (`src/crypto/x509.c`): before the root signature loop, match the last served certificate's subject and SubjectPublicKeyInfo against each bundled root and accept on exact identity match without signature verification; keep signature verification as fallback; apply the shortcut only when the chain has at least two certificates so a lone self-signed certificate still verifies. Verify with new tests in `tests/crypto`: a chain that includes the root validates (min-of-N timing assertion `best_with * 2 < best_without * 3`, one P-384 verify each), a chain without the root still validates, a single forged copy of a root with a broken self-signature is rejected (`test_x509_single_cert_identity_not_trusted`), and a two-cert chain served with a corrupted root self-signature is accepted through the identity path deterministically

## 6. Integration verification

- [x] 6.1 The affected suites (async, network, http, tls, bignumber, crypto) must pass on Windows and Linux; unrelated pre-existing failures (e.g. the missing `tests/file_exists` fixture dirs) are documented, and the full-suite runners must not report new failures. Verified: `run-tests-windows-amd64.bat` exit 0 (only the two pre-existing `tests/file_exists` fixture assertions fail), Linux per-suite builds+runs of async, bignumber, crypto, http, network, tls, trace all exit 0, and both test trees are warning-free under `-Wall -Wextra -Werror` on Windows and Linux
- [x] 6.2 Style gate: verify that all ADDED lines in the touched files obey the file's existing style (tabs in C code, <=80 columns). A whole-repo `code-format.bat` is not used: the repo is not clang-format-clean at HEAD under the installed clang-format 22 (thousands of pre-existing violations, and it re-sorts includes despite `SortIncludes: false`), so running it would rewrite unrelated code.
- [x] 6.3 Spike-replay check: build the scratch instrumented program from a fresh copy of the patched sources and run 40 sequential HTTPS GETs to `https://api.github.com/repos/nebojsa-simic/fundamental/releases/latest` with a 30 s deadline; verify all attempts complete successfully and the scratch pool counter shows zero slots in use after every attempt. Verified: 40/40 `ASYNC_COMPLETED`, `code=0`, `busy=0` after every request, slowest attempt 9.8 s (well under the 30 s deadline), no timeouts or pool exhaustion

## Workflow follow-up

- Re-vendor into `../fundamental-cli` (remove stale vendored files) and run its smoke tests on Windows and Linux.
- Open a follow-up issue for the `fun_async_await` busy-wait (no sleep in the poll loop) observed during exploration.
- Archive the change after review requirements are satisfied.
