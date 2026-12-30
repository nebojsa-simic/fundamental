/* dns module tests — query construction and response parsing */
#include "fundamental/console/console.h"
#include "fundamental/dns/dns.h"
#include "fundamental/string/string.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

static int g_failures;

static void expect(int cond, const char *name)
{
	if (cond) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
	} else {
		fun_console_write("FAIL: ");
		fun_console_write_line(name);
		g_failures++;
	}
}

static int bytes_eq(const uint8_t *a, const uint8_t *b, size_t n)
{
	for (size_t i = 0; i < n; i++)
		if (a[i] != b[i])
			return 0;
	return 1;
}

static void test_build_query(void)
{
	uint8_t buf[64];
	size_t n = fun_dns_build_query(buf, sizeof(buf), "example.com", 0x1234);
	static const uint8_t header[] = { 0x12, 0x34, 0x01, 0x00, 0x00, 0x01,
									  0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	static const uint8_t qname[] = { 0x07, 'e',	 'x',  'a',	 'm', 'p',
									 'l',  'e',	 0x03, 'c',	 'o', 'm',
									 0x00, 0x00, 0x01, 0x00, 0x01 };

	expect(n == 12 + 13 + 4, "test_build_query_length");
	expect(bytes_eq(buf, header, sizeof(header)), "test_build_query_header");
	expect(bytes_eq(buf + 12, qname, sizeof(qname)),
		   "test_build_query_question");
}

static void test_parse_response(void)
{
	static const uint8_t resp[] = {
		0x12, 0x34, 0x81, 0x80, 0x00, 0x01, 0x00, 0x01, 0x00,
		0x00, 0x00, 0x00, /* header */
		0x07, 'e',	'x',  'a',	'm',  'p',	'l',  'e',	0x03,
		'c',  'o',	'm',  0x00, 0x00, 0x01, 0x00, 0x01, /* question */
		0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00,
		0x3C, 0x00, 0x04, 0x5D, 0xB8, 0xD8, 0x22 /* answer: 93.184.216.34 */
	};
	uint8_t ip[4];
	int rc = fun_dns_parse_response(resp, sizeof(resp), 0x1234, ip);

	expect(rc == 0, "test_parse_response_a");
	expect(rc == 0 && ip[0] == 93 && ip[1] == 184 && ip[2] == 216 &&
			   ip[3] == 34,
		   "test_parse_response_value");
	expect(fun_dns_parse_response(resp, sizeof(resp), 0x9999, ip) != 0,
		   "test_parse_response_wrong_id");

	{
		uint8_t bad[sizeof(resp)];
		for (size_t i = 0; i < sizeof(resp); i++)
			bad[i] = resp[i];
		bad[3] = 0x83; /* RCODE = 3 (NXDOMAIN) */
		expect(fun_dns_parse_response(bad, sizeof(bad), 0x1234, ip) != 0,
			   "test_parse_response_nxdomain");
	}
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	test_build_query();
	test_parse_response();

	{
		uint8_t ip[4];
		if (fun_dns_resolve_a("github.com", ip) == 0) {
			fun_console_write(GREEN_CHECK);
			fun_console_write_line(" live resolve github.com");
		} else {
			fun_console_write_line("skip live resolve github.com (no network)");
		}
	}

	if (g_failures) {
		char line[64];
		StringTemplateParam params[] = { { "count",
										   { .intValue = g_failures } } };
		fun_string_template("Failures: #{count}", params, 1, line,
							sizeof(line));
		fun_console_write_line(line);
		fun_console_flush();
		return 1;
	}

	fun_console_write_line("All dns tests passed.");
	fun_console_flush();
	return 0;
}