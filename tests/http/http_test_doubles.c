/*
 * Test-only TLS and DNS doubles for tests/http.
 *
 * Platform-neutral, freestanding and test-source-policy clean. TLS record
 * encryption/decryption use plaintext 5-byte TLS record framing so HTTPS
 * redirect exchanges run over a local plain-TCP peer.
 */
#include <stddef.h>
#include <stdint.h>

#include "fundamental/dns/dns.h"
#include "fundamental/error/error.h"
#include "fundamental/network/network.h"
#include "fundamental/tls/tls.h"

#include "http_test_doubles.h"

#define HTTP_TEST_MAX_CALLS 128
#define HTTP_TEST_MAX_HANDSHAKES 8

struct TlsHandshake {
	int in_use;
	char hostname[256];
	TlsSessionKeys keys;
};

static struct TlsHandshake g_handshakes[HTTP_TEST_MAX_HANDSHAKES];
static TlsSessionKeys g_zero_keys;
static char g_tls_hosts[HTTP_TEST_MAX_CALLS][256];
static size_t g_tls_host_count;
static int g_tls_stall;

static char g_dns_hosts[HTTP_TEST_MAX_CALLS][256];
static uint16_t g_dns_ports[HTTP_TEST_MAX_CALLS];
static size_t g_dns_call_count;
static uint16_t g_dns_port_override;
static int g_dns_fail;

static void test_copy_str(char *dst, size_t cap, const char *src)
{
	size_t i = 0;

	if (!cap)
		return;
	if (src) {
		while (src[i] != '\0' && i + 1 < cap) {
			dst[i] = src[i];
			i++;
		}
	}
	dst[i] = '\0';
}

static void test_zero_memory(void *ptr, size_t len)
{
	uint8_t *p = (uint8_t *)ptr;

	for (size_t i = 0; i < len; i++)
		p[i] = 0;
}

void fun_http_test_reset(void)
{
	g_tls_host_count = 0;
	g_tls_stall = 0;
	g_dns_call_count = 0;
	g_dns_port_override = 0;
	g_dns_fail = 0;
	for (size_t i = 0; i < HTTP_TEST_MAX_HANDSHAKES; i++)
		g_handshakes[i].in_use = 0;
}

void fun_http_test_tls_set_stall(int stall)
{
	g_tls_stall = stall ? 1 : 0;
}

int fun_http_test_tls_stall(void)
{
	return g_tls_stall;
}

size_t fun_http_test_tls_hostname_count(void)
{
	return g_tls_host_count;
}

const char *fun_http_test_tls_hostname_at(size_t index)
{
	if (index >= g_tls_host_count)
		return "";
	return g_tls_hosts[index];
}

void fun_http_test_dns_set_connect_port_override(uint16_t port)
{
	g_dns_port_override = port;
}

void fun_http_test_dns_set_fail(int fail)
{
	g_dns_fail = fail ? 1 : 0;
}

size_t fun_http_test_dns_call_count(void)
{
	return g_dns_call_count;
}

const char *fun_http_test_dns_host_at(size_t index)
{
	if (index >= g_dns_call_count)
		return "";
	return g_dns_hosts[index];
}

uint16_t fun_http_test_dns_port_at(size_t index)
{
	if (index >= g_dns_call_count)
		return 0;
	return g_dns_ports[index];
}

/* ------------------------------------------------------------------
 * TLS weak-boundary doubles (plaintext record framing)
 * ------------------------------------------------------------------ */

size_t fun_tls_default_roots(fun_crypto_x509_cert *roots, size_t max_roots)
{
	(void)roots;
	(void)max_roots;
	return 0;
}

TlsHandshake *
fun_tls_handshake_create(const char *hostname,
						 const fun_crypto_x509_cert *trusted_roots,
						 size_t num_roots, int64_t now_unix)
{
	struct TlsHandshake *hs = (struct TlsHandshake *)0;

	(void)trusted_roots;
	(void)num_roots;
	(void)now_unix;

	if (g_tls_host_count < HTTP_TEST_MAX_CALLS) {
		test_copy_str(g_tls_hosts[g_tls_host_count], 256, hostname);
		g_tls_host_count++;
	}
	for (size_t i = 0; i < HTTP_TEST_MAX_HANDSHAKES; i++) {
		if (!g_handshakes[i].in_use) {
			hs = &g_handshakes[i];
			break;
		}
	}
	if (!hs)
		return (TlsHandshake *)0;
	hs->in_use = 1;
	test_copy_str(hs->hostname, sizeof(hs->hostname), hostname);
	test_zero_memory(&hs->keys, sizeof(hs->keys));
	return (TlsHandshake *)hs;
}

void fun_tls_handshake_destroy(TlsHandshake *hs)
{
	if (!hs)
		return;
	for (size_t i = 0; i < HTTP_TEST_MAX_HANDSHAKES; i++) {
		if ((TlsHandshake *)&g_handshakes[i] == hs) {
			g_handshakes[i].in_use = 0;
			return;
		}
	}
}

int fun_tls_handshake_step(TlsHandshake *hs, TlsSendFn send_fn,
						   TlsRecvFn recv_fn, void *ctx)
{
	(void)hs;
	(void)send_fn;
	(void)recv_fn;
	(void)ctx;
	if (g_tls_stall)
		return TLS_HS_PENDING;
	return TLS_HS_DONE;
}

const TlsSessionKeys *fun_tls_handshake_keys(const TlsHandshake *hs)
{
	if (!hs)
		return &g_zero_keys;
	return &hs->keys;
}

ErrorResult fun_tls_handshake_error(const TlsHandshake *hs)
{
	(void)hs;
	return ERROR_RESULT_TLS_HANDSHAKE_FAILED;
}

int fun_tls_record_encrypt(uint8_t content_type, const uint8_t write_key[16],
						   const uint8_t write_iv[4], uint64_t seq,
						   const uint8_t *plaintext, size_t plaintext_len,
						   uint8_t *out, size_t out_capacity, size_t *out_len)
{
	(void)write_key;
	(void)write_iv;
	(void)seq;

	if (!out || !out_len || plaintext_len > TLS_MAX_PLAINTEXT)
		return TLS_RECORD_ERR_MALFORMED;
	if (out_capacity < TLS_RECORD_HEADER_LEN + plaintext_len)
		return TLS_RECORD_ERR_BUFFER_TOO_SMALL;
	out[0] = content_type;
	out[1] = TLS_VERSION_MAJOR;
	out[2] = TLS_VERSION_MINOR;
	out[3] = (uint8_t)((plaintext_len >> 8) & 0xFF);
	out[4] = (uint8_t)(plaintext_len & 0xFF);
	for (size_t i = 0; i < plaintext_len; i++)
		out[TLS_RECORD_HEADER_LEN + i] = plaintext[i];
	*out_len = TLS_RECORD_HEADER_LEN + plaintext_len;
	return TLS_RECORD_OK;
}

int fun_tls_record_decrypt(const uint8_t read_key[16], const uint8_t read_iv[4],
						   uint64_t seq, const uint8_t *record,
						   size_t record_len, uint8_t *out, size_t out_capacity,
						   uint8_t *out_content_type, size_t *out_len)
{
	size_t plen;

	(void)read_key;
	(void)read_iv;
	(void)seq;

	if (!record || record_len < TLS_RECORD_HEADER_LEN)
		return TLS_RECORD_ERR_MALFORMED;
	if (record[1] != TLS_VERSION_MAJOR || record[2] != TLS_VERSION_MINOR)
		return TLS_RECORD_ERR_MALFORMED;
	plen = ((size_t)record[3] << 8) | (size_t)record[4];
	if (plen > TLS_MAX_PLAINTEXT || record_len < TLS_RECORD_HEADER_LEN + plen)
		return TLS_RECORD_ERR_MALFORMED;
	if (!out || !out_content_type || !out_len)
		return TLS_RECORD_ERR_MALFORMED;
	if (out_capacity < plen)
		return TLS_RECORD_ERR_BUFFER_TOO_SMALL;
	for (size_t i = 0; i < plen; i++)
		out[i] = record[TLS_RECORD_HEADER_LEN + i];
	*out_content_type = record[0];
	*out_len = plen;
	return TLS_RECORD_OK;
}

int fun_tls_record_parse_header(const uint8_t header[TLS_RECORD_HEADER_LEN],
								uint8_t *content_type, size_t *length)
{
	size_t plen;

	if (!header || !content_type || !length)
		return TLS_RECORD_ERR_MALFORMED;
	if (header[1] != TLS_VERSION_MAJOR || header[2] != TLS_VERSION_MINOR)
		return TLS_RECORD_ERR_MALFORMED;
	plen = ((size_t)header[3] << 8) | (size_t)header[4];
	if (plen > TLS_MAX_PLAINTEXT)
		return TLS_RECORD_ERR_MALFORMED;
	*content_type = header[0];
	*length = plen;
	return TLS_RECORD_OK;
}

/* ------------------------------------------------------------------
 * Test-only DNS resolver
 * ------------------------------------------------------------------ */

NetworkAddressResult fun_dns_resolve(const char *hostname, uint16_t port)
{
	NetworkAddressResult result;
	uint8_t *p;

	result.error = ERROR_RESULT_NO_ERROR;

	if (g_dns_call_count < HTTP_TEST_MAX_CALLS) {
		test_copy_str(g_dns_hosts[g_dns_call_count], 256, hostname);
		g_dns_ports[g_dns_call_count] = port;
		g_dns_call_count++;
	}
	if (g_dns_fail) {
		result.error = ERROR_RESULT_DNS_RESOLVE_FAILED;
		return result;
	}

	p = (uint8_t *)&result.value;
	for (size_t i = 0; i < sizeof(result.value); i++)
		p[i] = 0;
	result.value.family = NETWORK_ADDRESS_IPV4;
	result.value.bytes[0] = 127;
	result.value.bytes[1] = 0;
	result.value.bytes[2] = 0;
	result.value.bytes[3] = 1;
	result.value.port = g_dns_port_override ? g_dns_port_override : port;
	return result;
}
