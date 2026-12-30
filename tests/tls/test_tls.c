/* TLS unit tests: PRF vectors, key derivation, record layer, ClientHello. */
#include <stdint.h>

#include "fundamental/console/console.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"
#include "fundamental/tls/tls.h"

static int g_fails = 0;

#define CHECK(cond, name)                 \
	do {                                  \
		if (!(cond)) {                    \
			fun_console_write("FAIL ");   \
			fun_console_write_line(name); \
			g_fails++;                    \
		} else {                          \
			fun_console_write("ok   ");   \
			fun_console_write_line(name); \
		}                                 \
	} while (0)

static size_t unhex(const char *h, uint8_t *out)
{
	size_tResult result =
		fun_string_from_hex(h, out, (size_t)(fun_string_length(h) / 2));
	if (fun_error_is_error(result.error))
		return 0;
	return result.value;
}

static void test_prf(void)
{
	uint8_t secret[16], seed[16], out[64], exp[64];
	const char *label = "test label";
	size_t n;

	unhex("9bbe436ba940f017b17652849a71db35", secret);
	unhex("a0ba9f936cda311827a6f796ffd5198c", seed);
	CHECK(fun_tls_prf_sha256(secret, 16, (const uint8_t *)label,
							 (size_t)fun_string_length(label), seed, 16, out,
							 64) == 0,
		  "prf call");
	n = unhex(
		"e3f229ba727be17b8d122620557cd453c2aab21d07c3d495329b52d4e61edb5a"
		"6b301791e90d35c9c9a46b4e14baf9af0fa022f7077def17abfd3797c0564bab",
		exp);
	CHECK(n == 64 &&
			  fun_memory_compare((Memory)out, (Memory)exp, 64).value == 0,
		  "prf SHA-256 vector");

	/* output_len == 0 must not write / must succeed */
	CHECK(fun_tls_prf_sha256(secret, 16, (const uint8_t *)label,
							 (size_t)fun_string_length(label), seed, 16, out,
							 0) == 0,
		  "prf zero-length output");
}

static void test_keys(void)
{
	uint8_t pms[64], cr[32], sr[32], ms[48], mse[48], seed[64];
	uint8_t kb[40], kbe[40];
	TlsSessionKeys keys;

	unhex("03036db4f2e81f7e0d51011ae5963b25c0fd168ae4a727f1cf7e3bda28d9cf2c"
		  "1df9153f0827b54a8cb7313b760cf7939affc0b288db5c68a85f74141423fa26",
		  pms);
	for (int i = 0; i < 32; i++) {
		cr[i] = (uint8_t)i;
		sr[i] = (uint8_t)(32 + i);
		seed[i] = cr[i];
		seed[32 + i] = sr[i];
	}
	CHECK(fun_tls_prf_label(pms, 64, "master secret", seed, 64, ms, 48) == 0,
		  "master secret call");
	unhex("e82b2816ef0ef56eb48014d789c7d8063a16cfd79f315f82d62cb654ba71a6d4"
		  "fe3c0f1e7c998761a0580c5f8194fe0c",
		  mse);
	CHECK(fun_memory_compare((Memory)ms, (Memory)mse, 48).value == 0,
		  "master secret vector");

	for (int i = 0; i < 32; i++) {
		seed[i] = sr[i];
		seed[32 + i] = cr[i];
	}
	fun_tls_prf_label(ms, 48, "key expansion", seed, 64, kb, 40);
	unhex("83a2b356503d7097d5b0437971567b48b92d9c00944c2d1ff082ea76dd5107a5"
		  "09ac928dfc37ed87",
		  kbe);
	CHECK(fun_memory_compare((Memory)kb, (Memory)kbe, 40).value == 0,
		  "key block vector");

	fun_tls_derive_keys(ms, cr, sr, &keys);
	CHECK(fun_memory_compare((Memory)keys.client_write_key, (Memory)kb, 16)
					  .value == 0 &&
			  fun_memory_compare((Memory)keys.server_write_key,
								 (Memory)(kb + 16), 16)
					  .value == 0 &&
			  fun_memory_compare((Memory)keys.client_write_iv,
								 (Memory)(kb + 32), 4)
					  .value == 0 &&
			  fun_memory_compare((Memory)keys.server_write_iv,
								 (Memory)(kb + 36), 4)
					  .value == 0,
		  "derive_keys layout");
}

static void test_record(void)
{
	uint8_t key[16], iv[4];
	const uint8_t *msg = (const uint8_t *)"the quick brown fox jumps over";
	size_t mlen = (size_t)fun_string_length((const char *)msg);
	uint8_t rec[512], plain[512];
	size_t rlen = 0, plen = 0;
	uint8_t ct = 0;
	int rc;

	for (int i = 0; i < 16; i++)
		key[i] = (uint8_t)(0xA0 + i);
	for (int i = 0; i < 4; i++)
		iv[i] = (uint8_t)(0x10 + i);

	rc = fun_tls_record_encrypt(TLS_CONTENT_APPLICATION_DATA, key, iv, 0, msg,
								mlen, rec, sizeof(rec), &rlen);
	CHECK(rc == TLS_RECORD_OK, "record encrypt");

	rc = fun_tls_record_decrypt(key, iv, 0, rec, rlen, plain, sizeof(plain),
								&ct, &plen);
	CHECK(rc == TLS_RECORD_OK && plen == mlen &&
			  fun_memory_compare((Memory)plain, (Memory)msg, mlen).value == 0 &&
			  ct == TLS_CONTENT_APPLICATION_DATA,
		  "record decrypt round-trip");

	rec[5 + 8 + 3] ^= 0x01;
	rc = fun_tls_record_decrypt(key, iv, 0, rec, rlen, plain, sizeof(plain),
								&ct, &plen);
	CHECK(rc == TLS_RECORD_ERR_BAD_MAC, "record tamper -> BAD_MAC");
}

/* ClientHello capture */
static uint8_t g_cap[2048];
static size_t g_cap_len;

static int cap_send(void *ctx, const uint8_t *data, size_t len)
{
	(void)ctx;
	for (size_t i = 0; i < len && g_cap_len < sizeof(g_cap); i++)
		g_cap[g_cap_len++] = data[i];
	return (int)len;
}
static int cap_recv(void *ctx, uint8_t *data, size_t len, size_t *got)
{
	(void)ctx;
	(void)data;
	(void)len;
	*got = 0;
	return 1; /* would block */
}

static void test_client_hello(void)
{
	TlsHandshake *hs;
	int st;
	size_t rec_len, hs_len, body;
	int found_sni = 0, found_cipher = 0, found_group = 0;

	g_cap_len = 0;
	hs = fun_tls_handshake_create(
		"example.com", (const fun_crypto_x509_cert *)0, 0, 1700000000);
	CHECK(hs != (TlsHandshake *)0, "handshake create");
	if (!hs)
		return;

	st = fun_tls_handshake_step(hs, cap_send, cap_recv, (void *)0);
	CHECK(st == TLS_HS_PENDING, "step returns pending waiting for server");

	CHECK(g_cap_len >= 9, "clienthello captured");
	if (g_cap_len >= 9) {
		rec_len = ((size_t)g_cap[3] << 8) | g_cap[4];
		CHECK(g_cap[0] == TLS_CONTENT_HANDSHAKE && g_cap[1] == 3 &&
				  g_cap[2] == 3 && g_cap_len == 5 + rec_len,
			  "record framing");
		CHECK(g_cap[5] == TLS_HANDSHAKE_CLIENT_HELLO, "handshake type");
		hs_len = ((size_t)g_cap[6] << 16) | ((size_t)g_cap[7] << 8) | g_cap[8];
		body = 9;
		CHECK(g_cap_len == 9 + hs_len, "handshake length");
		CHECK(g_cap[body] == 3 && g_cap[body + 1] == 3, "client version 1.2");

		for (size_t i = body; i + 4 < g_cap_len; i++) {
			if (g_cap[i] == 0xC0 && g_cap[i + 1] == 0x2B)
				found_cipher = 1;
			if (g_cap[i] == 0x00 && g_cap[i + 1] == 0x17)
				found_group = 1;
		}
		for (size_t i = body; i + 11 < g_cap_len; i++) {
			if (fun_memory_compare((Memory)(g_cap + i), (Memory) "example.com",
								   11)
					.value == 0)
				found_sni = 1;
		}
		CHECK(found_cipher, "clienthello advertises C02B");
		CHECK(found_group, "clienthello advertises secp256r1");
		CHECK(found_sni, "clienthello carries SNI hostname");
	}

	fun_tls_handshake_destroy(hs);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	test_prf();
	test_keys();
	test_record();
	test_client_hello();

	if (g_fails) {
		char count[32];
		fun_string_from_int((int64_t)g_fails, 10, count, sizeof(count));
		fun_console_write_line("");
		fun_console_write(count);
		fun_console_write_line(" FAILURE(S)");
		fun_console_flush();
		return 1;
	}
	fun_console_write_line("");
	fun_console_write_line("ALL TESTS PASSED");
	fun_console_flush();
	return 0;
}