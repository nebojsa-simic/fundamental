# Design

## Context

Spike findings (scratch instrumented build, Windows, 2026-12):

- `fun_crypto_x509_validate_chain_at` (`src/crypto/x509.c`) costs ~33 s
  (-O0) / ~9-11 s (`-Os`, the CLI's flags) for GitHub's 3-cert chain: one ECDSA
  P-256 verify (~0.9 s / ~0.2 s) **plus two ECDSA P-384 verifies** (~15.9 s /
  ~4.2-5.5 s each). P-384 has no fast modular-reduction path, so every modular
  multiply runs `reduce_generic` (`src/bignumber/bignumber.c`): bit-by-bit long
  division, `n*2*32` = 768 iterations of a 12-limb shift + conditional
  subtract. The second P-384 verify is the root loop re-verifying the served
  root's self-signature.
- GitHub closes an idle TLS connection ~30 s after ClientHello. When validation
  is slower than that, the client sees `recv() == 0` mid-handshake, which
  `arch/network/*/network.c` returns as `-1` (hard error), so the caller gets
  `ERROR_CODE_NETWORK_RECEIVE_FAILED` (235). The Windows arch file carries a
  TODO acknowledging the conflation (`arch/network/windows-amd64/network.c`;
  the Linux file has the same conflation without the comment); the
  `NETWORK_CLOSED` branches that consumers
  already contain (`src/network/network.c`, `src/tls/tls_handshake.c`)
  are unreachable today.
- When instead the CLI's `fun_async_await(30000)` deadline fires first, the
  await simply returns (`src/async/async.c`): the ~16 KB `HttpState` leaks,
  and the pool slot stays `in_use=1` with an open socket. Spike 2 proved the
  wedge: 16 sequential timeouts → `busy=16` → the 17th connect fails instantly
  with `ERROR_CODE_NETWORK_CONNECT_FAILED` (231). Hard-error paths were traced
  and release cleanly; only the timeout path leaks.
- Offline spike 3: a graceful FIN mid-response yields `recv() == 0`; an abortive
  close yields `WSAECONNRESET` (10054). Both currently report 235.

## Goals / Non-Goals

Goals:

- A full GitHub-like HTTPS GET completes reliably under a 30 s budget on this
  class of machine, at `-Os` and `-O0`.
- Resource safety: no leaked states, slots, or sockets after timeouts.
- Correct error attribution: graceful close vs hard receive error.

Non-Goals:

- CLI retry-policy changes (`fundamental-cli/src/fun/vendor.c`).
- Cancellation support for non-network async ops (file, process, stream) — they
  keep the no-cleanup behavior; the convention is opt-in per poll function.
- Pool configurability (in-flight `configurable-connection-pool` change).
- P-256 EC verify performance (~0.2 s at `-Os`): tolerated; same techniques can
  be applied later if needed.
- chkstk/freestanding stack probing (issue #5).

## Decisions

### D1. EOF contract: arch recv returns -2 for graceful close

`fun_network_arch_tcp_recv` gains rc `-2` = "peer closed gracefully, zero bytes
read". rc semantics become: `0` ok, `1` would-block, `-1` hard error, `-2` EOF.
Alternatives considered: returning "ok with 0 bytes" (BSD style) — rejected:
a naive caller looping on `rc == 0 && got == 0` would spin forever instead of
failing cleanly. The consumers map `-2` to `NETWORK_CLOSED`:

- `poll_recv_exact` (plain): `-2` → `NETWORK_CLOSED` (replaces the dead
  `got == 0` branch).
- `poll_recv_exact_tls` (both record loops): `-2` → `NETWORK_CLOSED`.
- `tls_hs_recv`: `-2` → return 0 with `*got = 0`, which activates the existing
  `n == 0 && got == 0 → NETWORK_CLOSED` branch in `read_record`
  (`src/tls/tls_handshake.c`); the bridge adopts `read_record`'s
  already-written end-of-stream convention (a zero-byte successful read), so
  the handshake layer needs no contract change.

Both Windows and Linux arch files change identically. The `-2` value is
specific to the TCP receive function; the UDP helper in the same arch files
already uses `-2` for its own timeout signal and is unaffected.

No dedicated offline record-phase EOF test is included: a replayed TLS flight
cannot pass ServerKeyExchange verification because the TLS 1.2 signature binds
`client_random` + `server_random`, so a recorded server flight cannot validate
against a fresh ClientHello. Coverage of the record-phase `-2` → `NETWORK_CLOSED`
mapping is the handshake-EOF test in `tests/network` plus the live 40-request
HTTPS replay (task 6.3); the record-loop mapping is symmetric with the plain
receive path, which is tested directly.

### D2. Timeout cancellation: final-poll convention, no struct change

On deadline expiry, `fun_async_await` / `fun_async_await_all` set
`result->status = ASYNC_ERROR; result->error = ERROR_RESULT_ASYNC_TIMEOUT` and
invoke `result->poll(result)` one last time, then re-assert the timeout
status/error so the deadline remains authoritative. This applies to the
`timeout_ms == 0` path as well: the zero path polls once for progress, and if
the op is still pending it performs the same single cancellation poll (the
async-await delta carries a MODIFIED requirement updating the zero semantics
accordingly; the previous "poll exactly once, always" contract would keep the
leak the change is fixing). Poll implementations detect
the cancel request by checking `result->error.code == ERROR_CODE_ASYNC_TIMEOUT`
at entry. Rationale over adding an explicit `cancel` callback field to
`AsyncResult`: many sites in this repo construct `AsyncResult` field-by-field
(e.g. `tests/async/test.c`, `src/network/server.c`, `src/process/process.c`)
and would be left with an uninitialized function pointer; downstream source
consumers hand-build results too. The
convention is opt-in per poll implementation, fully source- and ABI-compatible,
and the documented contract in `include/fundamental/async/async.h` is updated.

Ownership rule: cancel releases exactly what the op itself owns. The owner is
the entry point that acquired the resource, not the poll function:

- `poll_connect` (plain TCP connect): the op acquired the pool slot → cancel =
  `pool_release(conn)`, `result->state = NULL`.
- `poll_tls_handshake`: serves both `fun_network_tls_connect` (op owns the
  slot) and `fun_network_tls_upgrade` (conn is caller-owned — releasing it
  would leave the caller with a dangling handle). A per-slot ownership flag
  (set by the connect entry points, cleared by the upgrade entry point) makes
  the cancel path release only what the entry point acquired. On a timed-out
  upgrade the cancel path releases the handshake state but not the connection:
  the caller still owns the socket/TLS buffers and disposes of them with
  `fun_network_tcp_close`. The socket stays open, but plaintext I/O is not
  meaningful after a partial ClientHello has been sent, and retrying the
  upgrade on the same connection is not supported.
- Handshake failure follows the same ownership rule: for a TLS connect the op
  releases the slot; for a caller-owned upgrade it destroys the handshake
  state and leaves the connection to the caller (`result->state = NULL`).
- On success both `poll_connect` and `poll_tls_handshake` clear `owns_conn`,
  so a later operation (or a stray re-poll) cannot mistake the caller's live
  connection for an op-owned slot.
- `poll_send` / `poll_recv_exact*`: the conn is caller-owned → cancel is a
  no-op; the HTTP layer closes the conn it still owns.
- `http_poll`: if the sub-op is pending, pre-mark `st->sub.error` with the
  timeout error **and invoke `st->sub.poll(&st->sub)` once** (this is what
  makes a connect-phase GET release the pool slot — `close_conn` alone is a
  no-op while the connect sub-op owns the slot), then `close_conn` +
  `free_state`.

Defensive guard: all cancel-aware polls return `ASYNC_ERROR` without
touching freed memory when `result->state` is already NULL (a cancelled result
re-polled is invalid but must not crash).

### D6. Pool acquire resets slot metadata

`pool_acquire` resets all scalar slot metadata (lengths, buffer capacities,
TLS keys and root count, the `op` union contents, flags), so a reused slot
starts clean. Pointer fields are owned and freed by `pool_release`, so acquire
does not reset them; release/acquire are the only slot transitions and must
not have to agree on scalar state for safety.

### D3. P-384 fast reduction: special-form reduction like reduce_p256

The secp384r1 prime is `p = 2^384 - 2^128 - 2^96 + 2^32 - 1`. Add
`reduce_p384` alongside `reduce_p256` in `src/bignumber/bignumber.c`, selected
when the modulus is the secp384r1 prime (mirroring `is_p256_prime`). The
mechanism follows `reduce_p256` (`src/bignumber/bignumber.c`): split
the 24-limb product into lo (below 2^384) and hi (the rest), then fold the
product down with `x = lo + hi*delta` where
`delta = 2^128 + 2^96 - 2^32 + 1`, applying each term as a fixed-shift
12-limb add/sub accumulate (`bn_acc_add_shifted` / `bn_acc_sub_shifted`) over
four fixed folds, with a **fixed iteration count** (no secret-dependent early
exit, matching the existing P-256 path's explicit design note) and a
branchless final conditional subtract. A handful of 12-limb passes replaces
the 768 bit-steps of `reduce_generic`, which is where the verify time goes
(768 iterations × 12-limb shift + conditional subtract per modular multiply,
vs ~144 limb-multiplies for the schoolbook product itself).
Wire-up: `fun_bignumber_modular_multiply` picks the fast path by modulus
identity (same mechanism as today). `ec_p384.c` is otherwise untouched.

Alternative considered: optimizing `reduce_generic` generally (e.g. limb-wise
division) — more invasive and benefits only this curve; the special-form path
is bounded, well-understood, and mirrors the existing proven P-256 approach.

Acceptance bound (from specs): one P-384 verify < 100 ms at `-Os`, < 2 s at
`-O0`. Spike data says the reduction dominates (~77x cost cut expected), so
the `-Os` 100 ms bound is the tight one and the `-O0` 2 s bound has wide
margin; both are asserted by a timing test. Latest measurements: the
independent harness reports min 64.7 / mean 68.0 / max 73.4 ms per P-384
verify at `-Os` on Linux and 60-87 ms on Windows, and ~320-360 ms at `-O0`
on Windows. The in-suite timing test now measures the minimum of 12
single-verify samples (a warm-up verify, then 12 independent one-verify
timings), which filters scheduler and clock noise. Before that change the
Linux QA host failed 3 of 15 runs with measured minima of 103.9 / 112.5 /
124.6 ms against the 100 ms bound, while the independent harness showed
64-74 ms for the same runs — the failures were scheduler/clock spikes, not
regressions. The `-Os` bound is the tight one; the `-O0` bound keeps a wide
margin.

Modular inverse: the current implementation is the constant-time binary
extended GCD (`bn_cswap_limbs` / `bn_halve_mod`), not the former Fermat
exponentiation. During Phase A the Fermat version was temporarily restored and
measured on Windows: ~1.84 s per verify at `-O0` and ~0.41 s per verify at
`-Os`. The `-Os` result exceeds the 100 ms bound, so the Fermat restoration was
discarded and the xgcd implementation was kept.

### D4. Trust-anchor identity match in chain validation

In `fun_crypto_x509_validate_chain_at`, before signature-verifying the last
chain certificate against each bundled root, first compare subject DN and
SubjectPublicKeyInfo bytes against each bundled root; an exact match accepts
the chain without any signature verification of the anchor (standard
trust-anchor semantics - the anchor is trusted by fiat). The shortcut applies
only when the chain has at least two certificates: a lone self-signed
certificate has no separately verified issuer above it, so it must still be
signature-verified against the bundle rather than trusted on identity alone.
If no identity match, fall back to the existing signature verification
filtered by issuer DN match.
Alternatives considered: verifying only once by deduplicating (the chain loop
already verified intermediate→served-root) - rejected because dedup cannot
distinguish a served root whose signature bytes are corrupted from an
attacker-supplied certificate with the same key and DN; exact identity of
subject + key is the sound criterion. Reordering the loops (root match first)
was rejected because the identity match makes the ordering moot.

### D5. HTTP body-close semantics

`HTTP_BODY_CLOSE` (no length, no chunked): absorb **only**
`ERROR_CODE_NETWORK_CLOSED` as normal completion; every other sub-error
(including `NETWORK_RECEIVE_FAILED`) fails the request via `http_fail`.
Length/chunked modes already fail on any sub-error; their failure code
naturally becomes `NETWORK_CLOSED` after D1. No new error codes.
Note: a TLS alert record during a body read already maps to
`ERROR_RESULT_NETWORK_CLOSED` (`src/network/network.c`), so an
alert-terminated close-delimited body will complete as success; this makes a
pre-existing conflation load-bearing and is accepted for this change (a
follow-up can distinguish alert types if needed).
Additionally, the new close-delimited tests exposed a pre-existing head-parse
defect: the status phase consumes the status line's CRLF, so a response with
an empty header block (`HTTP/1.1 200 OK\r\n\r\n`) never matched the
`\r\n\r\n` head terminator and body bytes were consumed as headers. The
HEADERS phase now also terminates the head on a leading blank line; covered
by the http-client delta requirement "Empty header block terminates the
response head".

## Risks / Trade-offs

- [Timing bounds are machine-dependent] → The spec bounds (100 ms at `-Os`,
  2 s at `-O0`) are asserted by the timing test itself; if significantly
  slower hardware requires re-baselining, both the test and the spec bound are
  updated together so the test keeps checking the spec.
- [Final-poll cancellation is an implicit convention] → Documented in
  `include/fundamental/async/async.h` and the async-await spec; poll
  implementations that ignore it and own no resources behave exactly as today.
  An implementation that ignores the marker still receives the extra final
  poll, which may advance a non-network operation (e.g. a process poll) one
  step before the timeout is returned.
- [reduce_p384 correctness] → Verified against the existing reduce_generic
  result in the bignumber test suite (random operand cross-check at test
  level), and the existing ECDSA P-384 vector tests in `tests/crypto` must
  keep passing through the `ec_p384.c` call path.
- [Linux parity] → arch recv change is mirrored in
  `arch/network/linux-amd64/network.c`; QA runs the full suite under WSL
  (fedora) as well as Windows.
- [Spike instrumentation] → The spike copies in the temp dir are throwaway;
  none of the library sources are pre-modified.

## Migration Plan

1. Land library changes; run full test suite (Windows + Linux).
2. Re-vendor into `../fundamental-cli` (removing stale vendored files), run its
   smoke tests, then a real `fun update` against api.github.com to confirm
   reliability end-to-end.
3. No API changes; consumers recompile only if they hand-build `AsyncResult`
   and want cancellation (not required).

## Open Questions

None. Spike runs answered the questions that shaped D1-D5.
