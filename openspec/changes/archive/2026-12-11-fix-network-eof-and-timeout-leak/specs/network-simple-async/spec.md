# Spec Delta

## ADDED Requirements

### Requirement: Graceful peer close is reported distinctly

A receive operation on an established TCP connection (plain or TLS-protected
application data; the handshake phase is specified by the tls capability) that
encounters a graceful close by the peer (end-of-stream indicated by the OS
receive call) SHALL fail with `ERROR_CODE_NETWORK_CLOSED`. Hard
receive errors (connection reset, network down, and similar OS-reported failures)
SHALL continue to fail with `ERROR_CODE_NETWORK_RECEIVE_FAILED`. The two cases
SHALL be distinguishable by error code.

#### Scenario: Peer closes connection mid-receive

- **WHEN** a server sends a partial response and then closes the TCP connection
  gracefully while the client is still waiting for bytes
- **THEN** the pending receive completes with `ASYNC_ERROR` and error code
  `ERROR_CODE_NETWORK_CLOSED`

#### Scenario: Peer resets connection mid-receive

- **WHEN** a server aborts the TCP connection (connection reset) while the client
  is still waiting for bytes
- **THEN** the pending receive completes with `ASYNC_ERROR` and error code
  `ERROR_CODE_NETWORK_RECEIVE_FAILED`

#### Scenario: Peer closes connection during TLS record receive

- **WHEN** a receive on a TLS-enabled connection is waiting for the next TLS
  record and the peer closes the TCP connection gracefully
- **THEN** the pending receive completes with `ASYNC_ERROR` and error code
  `ERROR_CODE_NETWORK_CLOSED`

### Requirement: Cancelled connect releases the connection slot

When a connect operation (plain TCP connect or TLS connect; a caller-owned
TLS upgrade is excluded) is still pending when its await
deadline expires, the timeout cancellation SHALL close the underlying socket and
return the connection slot to the internal pool, so that later connect operations
in the same process are not starved by abandoned connections.

#### Scenario: Repeated timeouts do not exhaust the connection pool

- **WHEN** more connect operations than the pool holds are started against a
  server that never completes the connection, each awaited with a short deadline
  that expires
- **THEN** every operation reports `ASYNC_TIMEOUT`, and a subsequent connect to a
  responsive server succeeds

### Requirement: Caller-owned TLS upgrade failures keep the slot

When a TLS upgrade of an established caller-owned connection is cancelled at its
await deadline or fails during the handshake, the network layer SHALL NOT return
the connection slot to the internal pool. The socket stays open and remains
owned by the caller, who must close it with `fun_network_tcp_close`; the failed
handshake state SHALL be released, and retrying the upgrade on the same
connection is not supported.

#### Scenario: Timed-out upgrade leaves the connection to the caller

- **WHEN** a TLS upgrade of a caller-owned connection is awaited with a short
  deadline against a peer that never answers the handshake
- **THEN** the await reports `ASYNC_TIMEOUT`, and the caller can still close the
  connection without corrupting the pool

#### Scenario: Failed upgrade leaves the connection to the caller

- **WHEN** a TLS upgrade of a caller-owned connection fails because the peer
  closes during the handshake
- **THEN** the await reports `NETWORK_CLOSED`, and the caller can still close the
  connection without corrupting the pool
