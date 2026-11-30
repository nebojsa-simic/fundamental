/*
 * github-fetch - fetch https://github.com/ over HTTPS and print the result.
 *
 * Demonstrates the HTTP/1.1 client on top of the TLS 1.2 + TCP transport,
 * exercising certificate chain validation against the embedded root CA store.
 *
 * DNS resolution is out of scope for the library: pass github.com's IP as an
 * argument (it may change over time).
 *
 * Usage: github-fetch [ip-address]   (default: 140.82.112.4)
 */
#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/http/http.h"
#include "fundamental/network/network.h"
#include "fundamental/string/string.h"

#define BODY_CAPACITY 8192

int main(int argc, char **argv)
{
	const char *ip = argc > 1 ? argv[1] : "140.82.112.4";
	char addr[64];
	NetworkAddressResult addr_result;
	HttpGet req;
	HttpResponse resp;
	char body[BODY_CAPACITY + 1];
	AsyncResult result;
	char line[512];

	fun_string_join(ip, ":443", addr, sizeof(addr));
	addr_result = fun_network_address_parse(addr);
	if (fun_error_is_error(addr_result.error)) {
		fun_console_error_line("invalid address (expected e.g. 140.82.112.4)");
		return 1;
	}

	{
		StringTemplateParam params[] = { { "addr", { .stringValue = addr } } };
		fun_string_template("Fetching https://github.com/  (${addr})", params, 1,
							line, sizeof(line));
		fun_console_write_line(line);
	}

	req.address = addr_result.value;
	req.host = "github.com";
	req.path = "/";
	req.user_agent = NULL;
	req.extra_headers = NULL;
	req.use_tls = 1;

	result = fun_http_get(&req, body, BODY_CAPACITY, &resp);
	fun_async_await(&result, 20000);

	if (result.status != ASYNC_COMPLETED) {
		StringTemplateParam params[] = {
			{ "code", { .intValue = result.error.code } }
		};
		fun_string_template("Request failed (error #{code})", params, 1, line,
							sizeof(line));
		fun_console_error_line(line);
		return 1;
	}

	{
		StringTemplateParam params[] = {
			{ "status", { .intValue = resp.status_code } },
			{ "bytes", { .intValue = (int64_t)resp.body_length } },
			{ "truncated", { .intValue = resp.truncated } },
			{ "redirects", { .intValue = resp.redirects_followed } },
		};
		fun_string_template(
			"HTTP #{status}  body=#{bytes} bytes  truncated=#{truncated}  "
			"redirects=#{redirects}",
			params, 4, line, sizeof(line));
		fun_console_write_line(line);
	}

	body[resp.body_length] = '\0';
	fun_console_write_line("");
	fun_console_write_line("Response body:");
	fun_console_write(body);
	fun_console_write_line("");

	return 0;
}