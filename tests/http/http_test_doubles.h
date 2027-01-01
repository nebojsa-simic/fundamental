#ifndef HTTP_TEST_DOUBLES_H
#define HTTP_TEST_DOUBLES_H

#include <stddef.h>
#include <stdint.h>

/*
 * Test-only TLS and DNS doubles for tests/http.
 *
 * The TLS functions satisfy the weak boundary in src/network/network.c using
 * plaintext record framing (no crypto/TLS stack is linked). The DNS function
 * satisfies fun_dns_resolve() so redirect targets can be observed and routed
 * to a local loopback peer without linking src/dns/dns.c.
 */

/* Reset recorded DNS/TLS calls, stall mode, DNS failure and port override. */
void fun_http_test_reset(void);

/* TLS handshake doubles: pending while stall is set, otherwise immediate. */
void fun_http_test_tls_set_stall(int stall);
int fun_http_test_tls_stall(void);

/* Recorded hostnames passed to fun_tls_handshake_create() (SNI/cert name). */
size_t fun_http_test_tls_hostname_count(void);
const char *fun_http_test_tls_hostname_at(size_t index);

/* DNS double configuration and recorded calls. */
void fun_http_test_dns_set_connect_port_override(uint16_t port);
void fun_http_test_dns_set_fail(int fail);
size_t fun_http_test_dns_call_count(void);
const char *fun_http_test_dns_host_at(size_t index);
uint16_t fun_http_test_dns_port_at(size_t index);

#endif /* HTTP_TEST_DOUBLES_H */
