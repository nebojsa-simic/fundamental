# Proposal

## Why

HTTPS GET requests (GitHub issue #4) fail intermittently and can wedge the whole
process after the first failure. Spike instrumentation (scratch build against
api.github.com, github.com, codeload.github.com) traced every observed failure to
one chain: certificate chain validation takes 9-33 s because ECDSA P-384
verification is pathologically slow (bit-by-bit long-division modular reduction,
and the matching root is signature-verified twice), which pushes the handshake
past the server's ~30 s idle-close (reported as `ERROR_CODE_NETWORK_RECEIVE_FAILED`
because a graceful close is indistinguishable from a hard read error) or past the
caller's await deadline (which abandons the request and leaks its HTTP state,
pool slot, and open socket until the 16-slot pool is exhausted and every later
request in the process fails).

## What Changes

- Add a fast P-384 modular-reduction path so an ECDSA P-384 signature verification
  completes in well under a second (measurable bound in specs) instead of ~4-16 s.
- Replace the Fermat-exponentiation modular inverse with a fixed-iteration binary
  xgcd (and make the big-number subtraction branchless) so one P-384 verification
  also fits the `-Os` time bound instead of spending ~0.4 s in inversion.
- Stop signature-verifying a chain certificate that already identity-matches a
  bundled trust anchor (subject + SPKI), removing the duplicate ~4-16 s P-384
  verification of the same pair. The shortcut applies to chains of two or more
  certificates, so a lone self-signed certificate still has to verify.
- Distinguish a graceful peer close (`recv() == 0`) from a hard receive error in
  the network arch layer and report `ERROR_CODE_NETWORK_CLOSED` instead of
  `ERROR_CODE_NETWORK_RECEIVE_FAILED` for plain, TLS record, and TLS handshake
  receives.
- Make an await timeout cancel the operation: on timeout the async core marks the
  result and invokes the poll function one final time so poll implementations can
  release owned resources (HTTP state, connection pool slot, open socket). A
  timed-out result is dead and must not be re-polled.
- Honor slot ownership on TLS-upgrade cancellation and handshake failure: an
  upgrade of a caller-owned connection releases the handshake state but not the
  connection slot, so the caller's handle stays valid until it closes it.
- Defensively reset connection slot state (buffer capacities, operation
  fields, TLS keys and root count) when a slot is acquired.

## Capabilities

### New Capabilities

(none)

### Modified Capabilities

- `network-simple-async`: receive operations report graceful close as
  `ERROR_CODE_NETWORK_CLOSED`; a cancelled connect op releases its pool slot and
  socket; a cancelled or failed caller-owned TLS upgrade releases the handshake
  state but keeps the connection with the caller.
- `tls`: handshake receive of a peer close reports `ERROR_CODE_NETWORK_CLOSED`.
- `async-await`: timeout marks the result, gives the poll function one final
  cancellation poll, and leaves owned resources released.
- `http-client`: close-delimited bodies complete only on a clean peer close;
  hard errors fail the request; a length/chunked body cut short by a peer close
  fails with `ERROR_CODE_NETWORK_CLOSED`; a timed-out GET releases its state and
  connection.
- `crypto`: P-384 ECDSA verification carries a measurable time bound; chain
  validation accepts a served certificate that identity-matches a bundled trust
  anchor without re-verifying the anchor's self-signature.

## Impact

- `arch/network/windows-amd64/network.c`, `arch/network/linux-amd64/network.c`
  (recv return-code contract gains an explicit EOF code)
- `src/network/network.c` (receive polls, handshake recv bridge, connect
  cancellation, caller-owned upgrade cancel/failure ownership, pool acquire
  reset)
- `src/async/async.c`, `include/fundamental/async/async.h` (timeout cancellation
  convention, documented contract)
- `src/http/http.c` (close handling per body mode, cancellation)
- `src/bignumber/bignumber.c` (P-384 reduction, fixed-iteration modular
  inverse, branchless subtraction)
- `src/crypto/x509.c` (trust-anchor identity match)
- Pre-existing Linux build breaks fixed so QA can build those suites:
  `arch/timing/linux-amd64/timing.c` (missing `<stdint.h>`),
  `tests/tls/build-linux-amd64.sh` and `tests/trace/build-linux-amd64.sh`
  (`-D_POSIX_C_SOURCE=200809L`)
- Tests: `tests/async`, `tests/network`, `tests/http`, `tests/tls`, `tests/bignumber`,
  `tests/crypto`
  (new EOF, cancellation, anchor-identity, and timing regression tests;
  Windows + Linux), plus new per-platform test units
  `tests/test_peer_{windows,linux}-amd64.c` (test-only loopback
  peer selected by the platform build scripts, behind
  `tests/network_peer.h`, deliberately outside the vendored trees)
  so shared test code contains no
  `#ifdef` for OS services (threads, raw sockets, sleeps)
- Consumers: `fundamental-cli` re-vendors and passes its smoke tests.
