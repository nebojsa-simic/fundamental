/*
 * github-fetch - resolve github.com and fetch https://github.com/ over HTTPS.
 *
 * Demonstrates DNS resolution, the HTTP/1.1 client, and the TLS 1.2 + TCP
 * transport with certificate chain validation against the embedded root store.
 *
 * Usage: github-fetch [host]   (default: github.com)
 */
#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/dns/dns.h"
#include "fundamental/http/http.h"
#include "fundamental/network/network.h"
#include "fundamental/string/string.h"

#define BODY_CAPACITY 8192

int main(int argc, char **argv)
{
	const char *host = argc > 1 ? argv[1] : "github.com";
	NetworkAddressResult addr_result;
	HttpGet req;
	HttpResponse resp;
	char body[BODY_CAPACITY + 1];
	AsyncResult result;
	char line[512];

	{
		StringTemplateParam params[] = { { "host", { .stringValue = host } } };
		fun_string_template("Resolving ${host}...", params, 1, line,
							sizeof(line));
		fun_console_write_line(line);
	}

	addr_result = fun_dns_resolve(host, 443);
	if (fun_error_is_error(addr_result.error)) {
		fun_console_error_line("DNS resolution failed");
		return 1;
	}

	{
		StringTemplateParam params[] = {
			{ "host", { .stringValue = host } },
			{ "a", { .intValue = addr_result.value.bytes[0] } },
			{ "b", { .intValue = addr_result.value.bytes[1] } },
			{ "c", { .intValue = addr_result.value.bytes[2] } },
			{ "d", { .intValue = addr_result.value.bytes[3] } },
		};
		fun_string_template("${host} -> #{a}.#{b}.#{c}.#{d}", params, 5, line,
							sizeof(line));
		fun_console_write_line(line);
	}

	{
		StringTemplateParam params[] = { { "host", { .stringValue = host } } };
		fun_string_template("Fetching https://${host}/", params, 1, line,
							sizeof(line));
		fun_console_write_line(line);
	}

	req.address = addr_result.value;
	req.host = host;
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