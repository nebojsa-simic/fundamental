# Spec Delta

## ADDED Requirements

### Requirement: Handshake peer close is reported as network closed

When the TLS handshake state machine's receive callback encounters a graceful
close by the peer before the handshake completes, the handshake SHALL fail with
`ERROR_CODE_NETWORK_CLOSED`. A hard receive error during the handshake SHALL
continue to fail with `ERROR_CODE_NETWORK_RECEIVE_FAILED`.

#### Scenario: Server closes connection during handshake

- **WHEN** a server accepts the TCP connection, receives the ClientHello, and
  closes the connection gracefully before sending any TLS record
- **THEN** the TLS connect operation completes with `ASYNC_ERROR` and error code
  `ERROR_CODE_NETWORK_CLOSED`
