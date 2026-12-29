#include "fundamental/json/json.h"
#include "fundamental/string/string.h"
#include "fundamental/memory/memory.h"
#include "fundamental/console/console.h"
#include <stdbool.h>

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define RED_CROSS "\033[0;31m✗\033[0m"

static int tests_passed = 0;
static int tests_failed = 0;

static void print_test_result(const char *test_name, int passed)
{
	if (passed) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(test_name);
		tests_passed++;
	} else {
		fun_console_write(RED_CROSS);
		fun_console_write(" ");
		fun_console_write_line(test_name);
		tests_failed++;
	}
}

// === Init ===

static void test_init_null(void)
{
	char data[] = "{}";
	int ok = 0;

	ErrorResult r = fun_json_init(NULL, data, 2);
	if (fun_error_is_error(r))
		ok++;

	FunJsonState state;
	r = fun_json_init(&state, NULL, 2);
	if (fun_error_is_error(r))
		ok++;

	print_test_result("fun_json_init null args", ok == 2);
}

static void test_init_empty(void)
{
	char data[] = "";
	FunJsonState state;
	ErrorResult r = fun_json_init(&state, data, 0);
	if (fun_error_is_error(r)) {
		print_test_result("fun_json_init empty input", 0);
		return;
	}

	FunJsonToken token;
	r = fun_json_next(&state, &token);
	print_test_result("fun_json_init empty input",
					  fun_error_is_ok(r) && token.type == FUN_JSON_TOKEN_END);
}

static void test_init_valid(void)
{
	char data[] = "{}";
	FunJsonState state;
	ErrorResult r = fun_json_init(&state, data, 2);
	print_test_result("fun_json_init valid", !fun_error_is_error(r));
}

// === Token iteration ===

static void test_simple_object(void)
{
	char data[] = "{\"key\":\"value\"}";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;

	fun_json_next(&state, &t);
	int ok = (t.type == FUN_JSON_OBJECT_START && t.depth == 1);

	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_KEY && t.length == 3 &&
				fun_memory_compare(t.value, "key", 3).value == 0);

	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_STRING &&
				fun_memory_compare(t.value, "value", 5).value == 0);

	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_OBJECT_END);

	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_TOKEN_END);

	print_test_result("fun_json_next simple object", ok);
}

static void test_nested_array(void)
{
	char data[] = "[[1,2],[3]]";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	int ok = 1;

	fun_json_next(&state, &t);
	ok &= (t.type == FUN_JSON_ARRAY_START && t.depth == 1);

	fun_json_next(&state, &t);
	ok &= (t.type == FUN_JSON_ARRAY_START && t.depth == 2);

	fun_json_next(&state, &t);
	ok &= (t.type == FUN_JSON_NUMBER && t.depth == 2 && t.parent_is_array &&
		   t.array_index == 0);

	fun_json_next(&state, &t);
	ok &= (t.type == FUN_JSON_NUMBER && t.depth == 2 && t.array_index == 1);

	fun_json_next(&state, &t);
	ok &= (t.type == FUN_JSON_ARRAY_END);

	fun_json_next(&state, &t);
	ok &= (t.type == FUN_JSON_ARRAY_START && t.depth == 2);

	fun_json_next(&state, &t);
	ok &= (t.type == FUN_JSON_NUMBER && t.depth == 2 && t.parent_is_array &&
		   t.array_index == 0);

	print_test_result("fun_json_next nested array tracking", ok);
}

// === Primitive values ===

static void test_string_value(void)
{
	char data[] = "\"hello world\"";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	int ok = (t.type == FUN_JSON_STRING && t.length == 11 &&
			  fun_memory_compare(t.value, "hello world", 11).value == 0);
	print_test_result("fun_json_next string value", ok);
}

static void test_integer_value(void)
{
	char data[] = "42";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	int ok = (t.type == FUN_JSON_NUMBER && t.length == 2 &&
			  fun_memory_compare(t.value, "42", 2).value == 0);
	print_test_result("fun_json_next integer", ok);
}

static void test_negative_number(void)
{
	char data[] = "-17";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	int ok = (t.type == FUN_JSON_NUMBER && t.length == 3 &&
			  fun_memory_compare(t.value, "-17", 3).value == 0);
	print_test_result("fun_json_next negative number", ok);
}

static void test_float_number(void)
{
	char data[] = "3.14";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	int ok = (t.type == FUN_JSON_NUMBER && t.length == 4 &&
			  fun_memory_compare(t.value, "3.14", 4).value == 0);
	print_test_result("fun_json_next float", ok);
}

static void test_literals(void)
{
	char d1[] = "true";
	FunJsonState state;
	fun_json_init(&state, d1, 4);
	FunJsonToken t;
	fun_json_next(&state, &t);
	int ok = (t.type == FUN_JSON_BOOL);

	char d2[] = "false";
	fun_json_init(&state, d2, 5);
	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_BOOL);

	char d3[] = "null";
	fun_json_init(&state, d3, 4);
	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_NULL);

	print_test_result("fun_json_next literals", ok);
}

// === String escaping ===

static void test_string_escapes(void)
{
	char data[] = "\"he\\\"llo\"";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	// Non-mutating: value has raw bytes, length counts escaped chars as 1
	int ok = (t.type == FUN_JSON_STRING && t.length == 6);

	char data2[] = "\"a\\\\b\"";
	fun_json_init(&state, data2, fun_string_length(data2));
	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_STRING && t.length == 3);

	char data3[] = "\"line\\nbreak\"";
	fun_json_init(&state, data3, fun_string_length(data3));
	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_STRING && t.length == 10);

	print_test_result("fun_json_next string escapes", ok);
}

static void test_unicode_escape(void)
{
	char data[] = "\"\\u0041\"";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	int ok = (t.type == FUN_JSON_STRING && t.length == 1);
	print_test_result("fun_json_next unicode escape", ok);
}

// === Error detection ===

static void test_error_unterminated_string(void)
{
	char data[] = "\"hello";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	ErrorResult r = fun_json_next(&state, &t);
	print_test_result("fun_json_next unterminated string",
					  fun_error_is_error(r));
}

static void test_error_invalid_number(void)
{
	char data[] = "01";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	ErrorResult r = fun_json_next(&state, &t);
	print_test_result("fun_json_next invalid number", fun_error_is_error(r));
}

static void test_error_unexpected_token(void)
{
	char data[] = "@@@";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	ErrorResult r = fun_json_next(&state, &t);
	print_test_result("fun_json_next unexpected token", fun_error_is_error(r));
}

// === Typed extractors ===

static void test_extract_int(void)
{
	char data[] = "42";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	int64_tResult r = fun_json_token_as_int(&t);
	int ok = (!fun_error_is_error(r.error) && r.value == 42);
	print_test_result("fun_json_token_as_int", ok);
}

static void test_extract_double(void)
{
	char data[] = "3.14";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	doubleResult r = fun_json_token_as_double(&t);
	int ok = (!fun_error_is_error(r.error) && r.value > 3.13 && r.value < 3.15);
	print_test_result("fun_json_token_as_double", ok);
}

static void test_extract_bool(void)
{
	char d1[] = "true";
	FunJsonState state;
	fun_json_init(&state, d1, 4);
	FunJsonToken t;
	fun_json_next(&state, &t);

	boolResult r = fun_json_token_as_bool(&t);
	int ok = (!fun_error_is_error(r.error) && r.value);

	char d2[] = "false";
	fun_json_init(&state, d2, 5);
	fun_json_next(&state, &t);
	r = fun_json_token_as_bool(&t);
	ok = ok && (!fun_error_is_error(r.error) && r.value);

	print_test_result("fun_json_token_as_bool", ok);
}

static void test_is_null(void)
{
	char d1[] = "null";
	FunJsonState state;
	fun_json_init(&state, d1, 4);
	FunJsonToken t;
	fun_json_next(&state, &t);

	boolResult r = fun_json_token_is_null(&t);
	int ok = (!fun_error_is_error(r.error) && r.value);

	char d2[] = "\"notnull\"";
	fun_json_init(&state, d2, fun_string_length(d2));
	fun_json_next(&state, &t);
	r = fun_json_token_is_null(&t);
	ok = ok && (!fun_error_is_error(r.error) && !r.value);

	print_test_result("fun_json_token_is_null", ok);
}

static void test_copy_string(void)
{
	char data[] = "\"hello world\"";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t);

	char out[32];
	ErrorResult r = fun_json_token_copy_string(&t, out, sizeof(out));
	int ok =
		(!fun_error_is_error(r) && fun_string_compare(out, "hello world") == 0);
	print_test_result("fun_json_token_copy_string", ok);
}

// === Query ===

static void test_query_string(void)
{
	const char *data =
		"{\"apps\":{\"http\":{\"servers\":{\"restic\":{\"listen\":[\":443\"]}}}}}";

	FunJsonToken t;
	ErrorResult r =
		fun_json_query(data, fun_string_length(data), "apps.http", &t);
	int ok = (!fun_error_is_error(r) && t.type == FUN_JSON_OBJECT_START);

	print_test_result("fun_json_query object", ok);
}

static void test_query_deep_string(void)
{
	const char *data =
		"{\"apps\":{\"http\":{\"servers\":{\"restic\":{\"handler\":\"restic\"}}}}}";

	FunJsonToken t;
	ErrorResult r = fun_json_query(data, fun_string_length(data),
								   "apps.http.servers.restic.handler", &t);
	int ok =
		(!fun_error_is_error(r) && t.type == FUN_JSON_STRING && t.length == 6 &&
		 fun_memory_compare(t.value, "restic", 6).value == 0);

	print_test_result("fun_json_query deep string", ok);
}

static void test_query_path_not_found(void)
{
	const char *data = "{\"a\":1}";
	FunJsonToken t;
	ErrorResult r = fun_json_query(data, fun_string_length(data), "b", &t);
	print_test_result("fun_json_query path not found", fun_error_is_error(r));
}

// === Convenience combinators ===

static void test_query_string_combinator(void)
{
	const char *data =
		"{\"name\":\"Alice\",\"age\":30,\"pi\":3.14,\"enabled\":true}";

	char out[64];
	ErrorResult r = fun_json_query_string(data, fun_string_length(data), "name",
										  out, sizeof(out));
	int ok = (!fun_error_is_error(r) && fun_string_compare(out, "Alice") == 0);

	int64_tResult ir = fun_json_query_int(data, fun_string_length(data), "age");
	ok = ok && (!fun_error_is_error(ir.error) && ir.value == 30);

	doubleResult dr =
		fun_json_query_double(data, fun_string_length(data), "pi");
	ok = ok &&
		 (!fun_error_is_error(dr.error) && dr.value > 3.13 && dr.value < 3.15);

	boolResult br =
		fun_json_query_bool(data, fun_string_length(data), "enabled");
	ok = ok && (!fun_error_is_error(br.error) && br.value);

	print_test_result("fun_json_query_* combinators", ok);
}

// === Array extractors ===

static void test_int_array(void)
{
	const char *data = "{\"nodes\":[0,1,2,3]}";
	int64_t out[8];
	uint64_tResult r = fun_json_query_int_array(data, fun_string_length(data),
												"nodes", out, 8);

	int ok = (!fun_error_is_error(r.error) && r.value == 4 && out[0] == 0 &&
			  out[1] == 1 && out[2] == 2 && out[3] == 3);
	print_test_result("fun_json_query_int_array", ok);
}

static void test_double_array(void)
{
	const char *data = "{\"max\":[1.0,1.0,0.0]}";
	double out[4];
	uint64_tResult r = fun_json_query_double_array(
		data, fun_string_length(data), "max", out, 4);

	int ok = (!fun_error_is_error(r.error) && r.value == 3 && out[0] > 0.99 &&
			  out[1] > 0.99 && out[2] < 0.01);
	print_test_result("fun_json_query_double_array", ok);
}

static void test_string_array(void)
{
	const char *data = "{\"hosts\":[\"a.com\",\"b.com\",\"c.com\"]}";
	char buf[256];
	uint64_tResult r = fun_json_query_string_array(
		data, fun_string_length(data), "hosts", buf, sizeof(buf));

	int ok = (!fun_error_is_error(r.error) && r.value == 3);

	// Walk buffer: strings are \0-separated
	char *p = buf;
	ok = ok && (fun_string_compare(p, "a.com") == 0);
	p += fun_string_length(p) + 1;
	ok = ok && (fun_string_compare(p, "b.com") == 0);
	p += fun_string_length(p) + 1;
	ok = ok && (fun_string_compare(p, "c.com") == 0);

	print_test_result("fun_json_query_string_array", ok);
}

static void test_empty_array(void)
{
	const char *data = "{\"empty\":[]}";
	int64_t out[4];
	uint64_tResult r = fun_json_query_int_array(data, fun_string_length(data),
												"empty", out, 4);

	print_test_result("fun_json_query_int_array empty",
					  !fun_error_is_error(r.error) && r.value == 0);
}

// === init_at_path ===

static void test_init_at_path(void)
{
	char data[] =
		"{\"apps\":{\"http\":{\"servers\":{\"restic\":{\"listen\":[\":443\"],\"routes\":[{}]}}}}}";
	FunJsonState state;
	uint64_t depth;
	ErrorResult r = fun_json_init_at_path(&state, data, fun_string_length(data),
										  "apps.http.servers.restic", &depth);

	int ok = !fun_error_is_error(r);

	FunJsonToken t;
	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_OBJECT_START);

	print_test_result("fun_json_init_at_path", ok);
}

// === Skip value ===

static void test_skip_value(void)
{
	char data[] = "{\"a\":{\"nested\":true},\"b\":42}";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t); // OBJECT_START
	fun_json_next(&state, &t); // KEY "a"

	// skip the value (nested object)
	fun_json_skip_value(&state);

	// next should be KEY "b"
	fun_json_next(&state, &t);
	int ok = (t.type == FUN_JSON_KEY && fun_json_token_value_equals(&t, "b"));

	fun_json_next(&state, &t);
	ok = ok && (t.type == FUN_JSON_NUMBER);

	print_test_result("fun_json_skip_value", ok);
}

// === Depth helpers ===

static void test_next_at(void)
{
	char data[] = "{\"a\":{\"b\":{\"c\":1}}}";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t); // OBJECT_START
	fun_json_next(&state, &t); // KEY "a"

	// skip nested stuff, get next token at depth 1
	fun_json_next_at(&state, 1, &t);

	int ok = (t.type == FUN_JSON_OBJECT_END);

	print_test_result("fun_json_next_at", ok);
}

static void test_find_key(void)
{
	char data[] = "{\"x\":1,\"target\":\"found\",\"y\":2}";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	fun_json_next(&state, &t); // OBJECT_START

	ErrorResult r = fun_json_find_key(&state, 1, "target", &t);
	int ok =
		(!fun_error_is_error(r) && t.type == FUN_JSON_STRING && t.length == 5 &&
		 fun_memory_compare(t.value, "found", 5).value == 0);

	print_test_result("fun_json_find_key", ok);
}

// === Non-mutating query idempotency ===

static void test_query_idempotent(void)
{
	const char *data = "{\"a\":\"val1\",\"b\":\"val2\",\"c\":\"val3\"}";
	uint64_t len = fun_string_length(data);

	char out1[64], out2[64];
	ErrorResult r1 = fun_json_query_string(data, len, "a", out1, sizeof(out1));
	ErrorResult r2 = fun_json_query_string(data, len, "b", out2, sizeof(out2));

	int ok = (!fun_error_is_error(r1) && !fun_error_is_error(r2) &&
			  fun_string_compare(out1, "val1") == 0 &&
			  fun_string_compare(out2, "val2") == 0);
	print_test_result("fun_json_query idempotent", ok);
}

// === Token value equals ===

static void test_token_value_equals(void)
{
	FunJsonState state;
	char data[] = "\"hello\"";
	fun_json_init(&state, data, fun_string_length(data));
	FunJsonToken t;
	fun_json_next(&state, &t);

	int ok = (fun_json_token_value_equals(&t, "hello") &&
			  !fun_json_token_value_equals(&t, "world") &&
			  !fun_json_token_value_equals(&t, "helloo"));

	print_test_result("fun_json_token_value_equals", ok);
}

// === for_each callback ===

static ErrorResult count_ints(FunJsonToken *element, uint64_t idx, void *ctx,
							  FunJsonState *state)
{
	(void)idx;
	(void)state;
	int64_t *total = (int64_t *)ctx;
	if (element->type != FUN_JSON_NUMBER)
		return ERROR_RESULT_JSON_TYPE_MISMATCH;
	*total += fun_json_token_as_int(element).value;
	return ERROR_RESULT_NO_ERROR;
}

static void test_for_each(void)
{
	const char *data = "{\"values\":[10,20,30,40]}";
	int64_t sum = 0;
	ErrorResult r = fun_json_for_each(data, fun_string_length(data), "values",
									  count_ints, &sum);
	int ok = (!fun_error_is_error(r) && sum == 100);

	print_test_result("fun_json_for_each", ok);
}

static ErrorResult count_objects(FunJsonToken *element, uint64_t idx, void *ctx,
								 FunJsonState *state)
{
	(void)idx;
	(void)element;
	(void)state;
	int64_t *count = (int64_t *)ctx;
	(*count)++;
	return ERROR_RESULT_NO_ERROR;
}

static void test_for_each_objects(void)
{
	const char *data = "{\"items\":[{\"a\":1},{\"b\":2},{\"c\":3}]}";
	int64_t count = 0;
	ErrorResult r = fun_json_for_each(data, fun_string_length(data), "items",
									  count_objects, &count);
	int ok = (!fun_error_is_error(r) && count == 3);

	print_test_result("fun_json_for_each objects", ok);
}

static void test_for_each_empty(void)
{
	const char *data = "{\"empty\":[]}";
	int64_t count = 0;
	ErrorResult r = fun_json_for_each(data, fun_string_length(data), "empty",
									  count_objects, &count);
	int ok = (!fun_error_is_error(r) && count == 0);

	print_test_result("fun_json_for_each empty", ok);
}

// === Streaming (feed / next / compact) ===

#define STREAM_LOG_MAX 256
#define STREAM_VALUE_MAX 32

// Token trace of one parse. Values are copied out as they are yielded, so the
// trace survives the buffer compaction that invalidates value pointers.
typedef struct {
	FunJsonTokenType type[STREAM_LOG_MAX];
	char value[STREAM_LOG_MAX][STREAM_VALUE_MAX];
	uint64_t length[STREAM_LOG_MAX];
	uint64_t depth[STREAM_LOG_MAX];
	uint64_t array_index[STREAM_LOG_MAX];
	bool parent_is_array[STREAM_LOG_MAX];
	uint64_t count;
	bool overflow;
} StreamLog;

static void stream_log_reset(StreamLog *log)
{
	log->count = 0;
	log->overflow = false;
}

static void stream_log_record(StreamLog *log, const FunJsonToken *token)
{
	if (log->count >= STREAM_LOG_MAX) {
		log->overflow = true;
		return;
	}

	uint64_t slot = log->count;
	uint64_t n = token->length;
	if (n > STREAM_VALUE_MAX - 1)
		n = STREAM_VALUE_MAX - 1;

	log->type[slot] = token->type;
	log->length[slot] = token->length;
	log->depth[slot] = token->depth;
	// Containers initialise the slot at their depth, so object-level tokens
	// report 0 and array elements their real index; both are compared.
	log->array_index[slot] = token->array_index;
	log->parent_is_array[slot] = token->parent_is_array;
	for (uint64_t i = 0; i < n; i++)
		log->value[slot][i] = token->value ? token->value[i] : '\0';
	log->value[slot][n] = '\0';
	log->count++;
}

static bool stream_log_equal(const StreamLog *a, const StreamLog *b)
{
	if (a->overflow || b->overflow || a->count != b->count)
		return false;

	for (uint64_t i = 0; i < a->count; i++) {
		if (a->type[i] != b->type[i] || a->length[i] != b->length[i] ||
			a->depth[i] != b->depth[i] ||
			a->array_index[i] != b->array_index[i] ||
			a->parent_is_array[i] != b->parent_is_array[i])
			return false;
		for (uint64_t k = 0; k < a->length[i] && k < STREAM_VALUE_MAX - 1; k++)
			if (a->value[i][k] != b->value[i][k])
				return false;
	}
	return true;
}

static void stream_copy_bytes(char *destination, const char *source,
							  uint64_t length)
{
	for (uint64_t i = 0; i < length; i++)
		destination[i] = source[i];
}

// Records complete tokens until the window is drained (END) or a token is
// incomplete. Both terminal kinds are reported through `stop`.
static ErrorResult stream_drain(FunJsonState *state, StreamLog *log,
								FunJsonTokenType *stop)
{
	while (1) {
		FunJsonToken token;
		ErrorResult err = fun_json_next(state, &token);
		if (fun_error_is_error(err))
			return err;
		if (token.type == FUN_JSON_INCOMPLETE ||
			token.type == FUN_JSON_TOKEN_END) {
			*stop = token.type;
			return ERROR_RESULT_NO_ERROR;
		}
		stream_log_record(log, &token);
	}
}

// Feeds `document` in fixed-size chunks and returns the first parse error, or
// NO_ERROR when the whole document is consumed without one.
static ErrorResult stream_parse_chunked_error(const char *document,
											  uint64_t length, uint64_t chunk)
{
	char window[512];
	uint64_t win = 0;

	FunJsonState state;
	ErrorResult err = fun_json_init(&state, window, 0);
	if (fun_error_is_error(err))
		return err;

	for (uint64_t fed = 0; fed < length;) {
		uint64_t take = length - fed < chunk ? length - fed : chunk;
		if (win + take > sizeof(window))
			return ERROR_RESULT_BUFFER_TOO_SMALL;
		stream_copy_bytes(window + win, document + fed, take);
		win += take;
		fed += take;

		err = fun_json_feed(&state, win);
		if (fun_error_is_error(err))
			return err;

		StreamLog log;
		stream_log_reset(&log);
		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		err = stream_drain(&state, &log, &stop);
		if (fun_error_is_error(err))
			return err;

		win = fun_json_compact(&state).value;
	}
	return ERROR_RESULT_NO_ERROR;
}

static bool stream_parse_oneshot(const char *document, uint64_t length,
								 StreamLog *log)
{
	char buffer[512];
	if (length > sizeof(buffer))
		return false;
	stream_copy_bytes(buffer, document, length);

	FunJsonState state;
	if (fun_error_is_error(fun_json_init(&state, buffer, length)))
		return false;

	stream_log_reset(log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	ErrorResult err = stream_drain(&state, log, &stop);
	return !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END;
}

typedef struct {
	char *data;
	uint64_t capacity;
	uint64_t length;
} StreamWindow;

// Caller-owned growth rule: grow before appending when the retained bytes plus
// the next read no longer fit.
static bool stream_window_reserve(FunJsonState *state, StreamWindow *window,
								  uint64_t extra, uint64_t *growths)
{
	if (window->length + extra <= window->capacity)
		return true;

	uint64_t wanted = window->capacity ? window->capacity : 1;
	while (wanted < window->length + extra)
		wanted *= 2;

	MemoryResult grown = fun_memory_reallocate(window->data, (size_t)wanted);
	if (fun_error_is_error(grown.error))
		return false;

	window->data = (char *)grown.value;
	window->capacity = wanted;
	state->_data = window->data;
	if (growths != NULL)
		(*growths)++;
	return true;
}

// Feeds `document` in fixed-size chunks, consuming every complete token before
// the next feed and optionally compacting the window after each batch. Growth
// is exercised when `initial_capacity` is smaller than the document.
static bool stream_parse_chunked(const char *document, uint64_t length,
								 uint64_t chunk, uint64_t initial_capacity,
								 bool compact, StreamLog *log,
								 uint64_t *growths)
{
	StreamWindow window;
	window.capacity = initial_capacity;
	window.length = 0;

	MemoryResult allocated = fun_memory_allocate((size_t)window.capacity);
	if (fun_error_is_error(allocated.error))
		return false;
	window.data = (char *)allocated.value;

	FunJsonState state;
	bool ok = !fun_error_is_error(fun_json_init(&state, window.data, 0));
	bool dropped = false;
	stream_log_reset(log);

	uint64_t fed = 0;
	while (ok && fed < length) {
		uint64_t take = length - fed < chunk ? length - fed : chunk;
		ok = stream_window_reserve(&state, &window, take, growths);
		if (!ok)
			break;

		stream_copy_bytes(window.data + window.length, document + fed, take);
		window.length += take;
		fed += take;

		if (fun_error_is_error(fun_json_feed(&state, window.length))) {
			ok = false;
			break;
		}

		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		if (fun_error_is_error(stream_drain(&state, log, &stop))) {
			ok = false;
			break;
		}

		if (compact) {
			uint64_t before = window.length;
			bool pending = state._pending;
			uint64_t keep = pending ? state._save_pos : state._pos;
			if (keep > before)
				keep = before;

			uint64_tResult compacted = fun_json_compact(&state);
			if (fun_error_is_error(compacted.error)) {
				ok = false;
				break;
			}
			// A no-op compaction would report the whole window retained.
			// The contract keeps exactly the bytes from the resume offset
			// (pending case) or the cursor, so a fully consumed window
			// retains nothing.
			if (compacted.value != before - keep) {
				ok = false;
				break;
			}
			if (compacted.value < before)
				dropped = true;
			window.length = compacted.value;
		}
	}

	// At least one batch must have discarded already-parsed bytes.
	ok = ok && (!compact || dropped);

	if (ok) {
		// A balanced document ends instead of staying incomplete.
		FunJsonToken token;
		ok = !fun_error_is_error(fun_json_next(&state, &token)) &&
			 token.type == FUN_JSON_TOKEN_END;
	}

	Memory memory = window.data;
	(void)fun_memory_free(&memory);
	return ok;
}

static const char STREAM_DOC[] = "{\"name\":\"box\",\"tags\":[true,false,null],"
								 "\"mesh\":{\"count\":12,\"weight\":-3.5e2},"
								 "\"ids\":[1,2,3]}";
#define STREAM_DOC_LEN ((uint64_t)(sizeof(STREAM_DOC) - 1))

static const char COMPACT_DOC[] =
	"{\"a\":[10,20,30],\"b\":[[1,2],[3]],\"c\":[{\"k\":1},{\"k\":2}]}";
#define COMPACT_DOC_LEN ((uint64_t)(sizeof(COMPACT_DOC) - 1))

static void test_stream_chunked_equivalence(void)
{
	static const uint64_t sizes[] = { 1, 7, 16, 64 };

	StreamLog base;
	StreamLog chunked;
	int ok = stream_parse_oneshot(STREAM_DOC, STREAM_DOC_LEN, &base);

	for (uint64_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
		// Evaluate every chunk size so a red run reports all of them.
		bool matched = stream_parse_chunked(STREAM_DOC, STREAM_DOC_LEN,
											sizes[i], STREAM_DOC_LEN, false,
											&chunked, NULL);
		if (matched)
			matched = stream_log_equal(&base, &chunked);
		ok = ok && matched;
	}

	print_test_result("streaming chunk sizes match one-shot parse", ok);
}

static void test_stream_compaction_small_chunks(void)
{
	static const uint64_t sizes[] = { 4, 8, 64 };

	StreamLog base;
	StreamLog chunked;
	int ok = stream_parse_oneshot(COMPACT_DOC, COMPACT_DOC_LEN, &base);

	for (uint64_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
		// Evaluate every chunk size so a red run reports all of them.
		bool matched = stream_parse_chunked(COMPACT_DOC, COMPACT_DOC_LEN,
											sizes[i], COMPACT_DOC_LEN, true,
											&chunked, NULL);
		if (matched)
			matched = stream_log_equal(&base, &chunked);
		ok = ok && matched;
	}

	print_test_result("streaming compaction matches one-shot parse", ok);
}

static void test_stream_compaction_caller_protocol(void)
{
	StreamLog base;
	StreamLog chunked;
	uint64_t growths = 0;
	int ok = stream_parse_oneshot(COMPACT_DOC, COMPACT_DOC_LEN, &base);
	// A 4-byte window with 5-byte appends has to grow; every append still
	// happens at the retained offset returned by fun_json_compact.
	bool parsed = stream_parse_chunked(COMPACT_DOC, COMPACT_DOC_LEN, 5, 4, true,
									   &chunked, &growths);
	if (parsed)
		parsed = stream_log_equal(&base, &chunked);
	ok = ok && parsed;
	ok = ok && growths > 0;

	print_test_result("streaming caller protocol and growth rule", ok);
}

static const char EXPONENT_DOC[] =
	"[1e123,1e-123,2E-99,{\"n\":-2.5e107,\"m\":1e+123}]";
#define EXPONENT_DOC_LEN ((uint64_t)(sizeof(EXPONENT_DOC) - 1))

static void test_stream_exponent_numbers(void)
{
	static const uint64_t stream_sizes[] = { 1, 7, 16, 64 };
	static const uint64_t compact_sizes[] = { 4, 8, 64 };

	StreamLog base;
	StreamLog chunked;
	int ok = stream_parse_oneshot(EXPONENT_DOC, EXPONENT_DOC_LEN, &base) ? 1 :
																		   0;

	// The one-shot parse reports every exponent in full.
	bool saw_long_exponent = false;
	for (uint64_t i = 0; i < base.count; i++) {
		if (base.type[i] == FUN_JSON_NUMBER && base.length[i] == 5 &&
			fun_string_compare(base.value[i], "1e123") == 0)
			saw_long_exponent = true;
	}
	ok = ok && saw_long_exponent;

	for (uint64_t i = 0; i < sizeof(stream_sizes) / sizeof(stream_sizes[0]);
		 i++) {
		bool matched = stream_parse_chunked(EXPONENT_DOC, EXPONENT_DOC_LEN,
											stream_sizes[i], EXPONENT_DOC_LEN,
											false, &chunked, NULL);
		if (matched)
			matched = stream_log_equal(&base, &chunked);
		ok = ok && matched;
	}

	for (uint64_t i = 0; i < sizeof(compact_sizes) / sizeof(compact_sizes[0]);
		 i++) {
		bool matched = stream_parse_chunked(EXPONENT_DOC, EXPONENT_DOC_LEN,
											compact_sizes[i], EXPONENT_DOC_LEN,
											true, &chunked, NULL);
		if (matched)
			matched = stream_log_equal(&base, &chunked);
		ok = ok && matched;
	}

	// Direct boundary case: a window that ends between exponent digits must
	// leave the number pending instead of reporting a truncated NUMBER.
	// 4-byte chunks over [1e123] then deliver exactly one NUMBER of length 5.
	static const char boundary[] = "[1e123]";
	char window[16];
	FunJsonState state;
	fun_json_init(&state, window, 0);
	stream_copy_bytes(window, boundary, 4);
	fun_json_feed(&state, 4);

	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	ErrorResult err = stream_drain(&state, &log, &stop);
	bool boundary_ok = !fun_error_is_error(err) &&
					   stop == FUN_JSON_INCOMPLETE && log.count == 1 &&
					   log.type[0] == FUN_JSON_ARRAY_START;

	stream_copy_bytes(window + 4, boundary + 4, 3);
	fun_json_feed(&state, 7);
	err = stream_drain(&state, &log, &stop);
	boundary_ok = boundary_ok && !fun_error_is_error(err) &&
				  stop == FUN_JSON_TOKEN_END && log.count == 3 &&
				  log.type[1] == FUN_JSON_NUMBER && log.length[1] == 5 &&
				  fun_string_compare(log.value[1], "1e123") == 0 &&
				  log.type[2] == FUN_JSON_ARRAY_END;
	ok = ok && boundary_ok;

	print_test_result("streaming multi-digit exponents match one-shot", ok);
}

static void test_repeated_colon_rejected(void)
{
	static const char *const documents[] = { "{\"a\"::1}", "{\"a\":::1}",
											 "[1::2]" };
	int ok = 1;

	for (uint64_t i = 0; i < sizeof(documents) / sizeof(documents[0]); i++) {
		uint64_t length = 0;
		while (documents[i][length])
			length++;

		char buffer[32];
		stream_copy_bytes(buffer, documents[i], length);
		FunJsonState state;
		fun_json_init(&state, buffer, length);
		StreamLog log;
		stream_log_reset(&log);
		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		ErrorResult err = stream_drain(&state, &log, &stop);
		ok = ok && fun_error_is_error(err) &&
			 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;

		err = stream_parse_chunked_error(documents[i], length, 3);
		ok = ok && fun_error_is_error(err) &&
			 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	}

	// The legal single colon still parses.
	static const char valid[] = "{\"a\":1}";
	char valid_buffer[16];
	stream_copy_bytes(valid_buffer, valid, sizeof(valid) - 1);
	FunJsonState valid_state;
	fun_json_init(&valid_state, valid_buffer, sizeof(valid) - 1);
	StreamLog valid_log;
	stream_log_reset(&valid_log);
	FunJsonTokenType valid_stop = FUN_JSON_INCOMPLETE;
	ErrorResult valid_err = stream_drain(&valid_state, &valid_log, &valid_stop);
	ok = ok && !fun_error_is_error(valid_err) &&
		 valid_stop == FUN_JSON_TOKEN_END && valid_log.count == 4 &&
		 valid_log.type[0] == FUN_JSON_OBJECT_START &&
		 valid_log.type[1] == FUN_JSON_KEY &&
		 valid_log.type[2] == FUN_JSON_NUMBER &&
		 valid_log.type[3] == FUN_JSON_OBJECT_END;
	valid_err = stream_parse_chunked_error(valid, sizeof(valid) - 1, 1);
	ok = ok && !fun_error_is_error(valid_err);

	// A colon run long enough to exhaust the stack at HEAD is rejected on the
	// second colon, so the recursion stays one frame deep.
	uint64_t colons = 1000000;
	uint64_t length = 4 + colons + 2;
	MemoryResult memory = fun_memory_allocate((size_t)length);
	ok = ok && !fun_error_is_error(memory.error);

	if (!fun_error_is_error(memory.error)) {
		char *document = (char *)memory.value;
		document[0] = '{';
		document[1] = '"';
		document[2] = 'a';
		document[3] = '"';
		for (uint64_t i = 0; i < colons; i++)
			document[4 + i] = ':';
		document[4 + colons] = '1';
		document[5 + colons] = '}';

		FunJsonState state;
		fun_json_init(&state, document, length);
		StreamLog log;
		stream_log_reset(&log);
		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		ErrorResult err = stream_drain(&state, &log, &stop);
		ok = ok && fun_error_is_error(err) &&
			 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
		(void)fun_memory_free(&memory.value);
	}

	print_test_result("repeated colons are rejected without deep recursion",
					  ok);
}

static void test_stream_compact_nothing_to_retain(void)
{
	char buffer[32];
	FunJsonState state;
	stream_copy_bytes(buffer, "{}", 2);
	fun_json_init(&state, buffer, 0);
	fun_json_feed(&state, 2);

	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	ErrorResult err = stream_drain(&state, &log, &stop);
	int ok = !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END;

	uint64_tResult compacted = fun_json_compact(&state);
	ok = ok && !fun_error_is_error(compacted.error) && compacted.value == 0;

	// The next bytes are parsed from offset 0 of the same window.
	stream_copy_bytes(buffer, "[1]", 3);
	fun_json_feed(&state, 3);
	stream_log_reset(&log);
	err = stream_drain(&state, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END;
	ok = ok && log.count == 3 && log.type[0] == FUN_JSON_ARRAY_START &&
		 log.type[1] == FUN_JSON_NUMBER &&
		 fun_string_compare(log.value[1], "1") == 0 &&
		 log.type[2] == FUN_JSON_ARRAY_END;

	print_test_result("streaming compaction with nothing to retain", ok);
}

static void test_stream_compact_null_state(void)
{
	uint64_tResult compacted = fun_json_compact(NULL);
	ErrorResult fed = fun_json_feed(NULL, 0);
	int ok = fun_error_is_error(compacted.error) &&
			 compacted.error.code == ERROR_CODE_NULL_POINTER &&
			 compacted.value == 0;
	ok = ok && fun_error_is_error(fed) && fed.code == ERROR_CODE_NULL_POINTER;

	print_test_result("streaming entry points reject a null state", ok);
}

static void test_stream_compact_pending_token(void)
{
	static const char document[] = "{\"a\":\"split-value\"}";
	uint64_t length = sizeof(document) - 1;
	char window[64];

	FunJsonState state;
	fun_json_init(&state, window, 0);

	// Window ends inside the value string.
	uint64_t fed = 12;
	stream_copy_bytes(window, document, fed);
	fun_json_feed(&state, fed);

	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_TOKEN_END;
	ErrorResult err = stream_drain(&state, &log, &stop);
	int ok = !fun_error_is_error(err) && stop == FUN_JSON_INCOMPLETE;
	ok = ok && state._pending;

	uint64_t expected_retained = fed - state._save_pos;
	uint64_tResult compacted = fun_json_compact(&state);
	ok = ok && !fun_error_is_error(compacted.error) && state._pending;
	ok = ok && compacted.value == expected_retained && expected_retained > 0;
	ok = ok && state._save_pos == 0 && state._pos == 0;

	stream_copy_bytes(window + compacted.value, document + fed, length - fed);
	fun_json_feed(&state, compacted.value + length - fed);
	err = stream_drain(&state, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END;
	ok = ok && log.count == 4 && log.type[2] == FUN_JSON_STRING &&
		 log.length[2] == 11 &&
		 fun_string_compare(log.value[2], "split-value") == 0 &&
		 log.type[3] == FUN_JSON_OBJECT_END;

	print_test_result("streaming compaction with a pending token", ok);
}

static void test_stream_pending_token_at_offset_zero(void)
{
	static const char document[] = "[\"abcdefghij\",42]";
	uint64_t length = sizeof(document) - 1;
	char window[64];

	FunJsonState state;
	fun_json_init(&state, window, 0);

	StreamLog log;
	stream_log_reset(&log);

	uint64_t fed = 0;
	uint64_t window_length = 0;
	bool saw_pending_at_zero = false;
	bool failed = false;

	while (fed < length) {
		window[window_length++] = document[fed++];
		if (fun_error_is_error(fun_json_feed(&state, window_length))) {
			failed = true;
			break;
		}

		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		if (fun_error_is_error(stream_drain(&state, &log, &stop))) {
			failed = true;
			break;
		}

		uint64_tResult compacted = fun_json_compact(&state);
		if (fun_error_is_error(compacted.error)) {
			failed = true;
			break;
		}
		window_length = compacted.value;

		if (state._pending && state._save_pos == 0 && state._pos == 0)
			saw_pending_at_zero = true;
	}

	FunJsonToken token;
	bool ok = !failed && !fun_error_is_error(fun_json_next(&state, &token)) &&
			  token.type == FUN_JSON_TOKEN_END;
	ok = ok && saw_pending_at_zero;
	ok = ok && log.count == 4 && log.type[0] == FUN_JSON_ARRAY_START &&
		 log.type[1] == FUN_JSON_STRING && log.length[1] == 10 &&
		 fun_string_compare(log.value[1], "abcdefghij") == 0 &&
		 log.type[2] == FUN_JSON_NUMBER && log.length[2] == 2;

	print_test_result("streaming pending token at offset zero", ok);
}

static void test_stream_input_exhausted_with_pending(void)
{
	char data[] = "{\"a\":12";
	FunJsonState state;
	fun_json_init(&state, data, 0);
	fun_json_feed(&state, sizeof(data) - 1);

	FunJsonToken token;
	int ok = !fun_error_is_error(fun_json_next(&state, &token)) &&
			 token.type == FUN_JSON_OBJECT_START;
	ok = ok && !fun_error_is_error(fun_json_next(&state, &token)) &&
		 token.type == FUN_JSON_KEY;
	ok = ok && !fun_error_is_error(fun_json_next(&state, &token)) &&
		 token.type == FUN_JSON_INCOMPLETE;
	ok = ok && state._pending;

	// No further bytes: the pending token keeps reporting itself, never an
	// error and never an unterminated-string failure.
	for (int i = 0; i < 2; i++)
		ok = ok && !fun_error_is_error(fun_json_next(&state, &token)) &&
			 token.type == FUN_JSON_INCOMPLETE;

	print_test_result("streaming exhausted input stays incomplete", ok);
}

static void test_stream_pending_marker_cleared_on_resume(void)
{
	char buffer[16];
	stream_copy_bytes(buffer, "{\"a\":12", 7);

	FunJsonState state;
	fun_json_init(&state, buffer, 0);
	// A fresh init has no pending token, so the feed does not rewind the
	// cursor.
	int ok = !state._pending && state._pos == 0;
	fun_json_feed(&state, 7);
	ok = ok && !state._pending && state._pos == 0;

	FunJsonToken token;
	fun_json_next(&state, &token);
	fun_json_next(&state, &token);
	ErrorResult err = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(err) && token.type == FUN_JSON_INCOMPLETE &&
		 state._pending;

	buffer[7] = '}';
	fun_json_feed(&state, 8);
	ok = ok && !state._pending && state._save_pos == 0;

	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	err = stream_drain(&state, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END;
	ok = ok && log.count == 2 && log.type[0] == FUN_JSON_NUMBER &&
		 fun_string_compare(log.value[0], "12") == 0 &&
		 log.type[1] == FUN_JSON_OBJECT_END;

	// Nothing is pending, so compaction takes the non-pending branch.
	uint64_tResult compacted = fun_json_compact(&state);
	ok = ok && !fun_error_is_error(compacted.error) && compacted.value == 0;

	err = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(err) && token.type == FUN_JSON_TOKEN_END;

	print_test_result("streaming pending marker cleared on resume", ok);
}

static void test_stream_array_index_after_rollback(void)
{
	uint64_t length = COMPACT_DOC_LEN;
	char window[128];

	FunJsonState state;
	fun_json_init(&state, window, 0);

	StreamLog log;
	stream_log_reset(&log);

	// Two 7-byte chunks end inside the third element of {"a":[10,20,30],...
	// so the comma at offset 11 is re-executed after the rollback.
	stream_copy_bytes(window, COMPACT_DOC, 7);
	fun_json_feed(&state, 7);
	FunJsonTokenType stop = FUN_JSON_TOKEN_END;
	ErrorResult err = stream_drain(&state, &log, &stop);
	int ok = !fun_error_is_error(err) && stop == FUN_JSON_INCOMPLETE;

	stream_copy_bytes(window + 7, COMPACT_DOC + 7, 7);
	fun_json_feed(&state, 14);
	err = stream_drain(&state, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_INCOMPLETE;
	ok = ok && state._pending && state._save_pos == 11 &&
		 state._array_index[2] == 1;

	stream_copy_bytes(window + 14, COMPACT_DOC + 14, length - 14);
	fun_json_feed(&state, length);
	stream_log_reset(&log);
	err = stream_drain(&state, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END;
	ok = ok && log.count > 0 && log.type[0] == FUN_JSON_NUMBER &&
		 log.array_index[0] == 2 && fun_string_compare(log.value[0], "30") == 0;

	print_test_result("streaming array index survives a comma rollback", ok);
}

static void test_stream_compaction_invalidates_values(void)
{
	char data[] = "{\"abc\":1}";
	FunJsonState state;
	fun_json_init(&state, data, sizeof(data) - 1);

	FunJsonToken token;
	fun_json_next(&state, &token); // OBJECT_START
	fun_json_next(&state, &token); // KEY "abc"

	// Copy before compacting, as a streaming caller must.
	char copy[8];
	uint64_t n = token.length < sizeof(copy) - 1 ? token.length :
												   sizeof(copy) - 1;
	stream_copy_bytes(copy, token.value, n);
	copy[n] = '\0';

	int ok = token.type == FUN_JSON_KEY && fun_string_compare(copy, "abc") == 0;

	uint64_tResult compacted = fun_json_compact(&state);
	ok = ok && !fun_error_is_error(compacted.error) && compacted.value == 3;
	// The pre-compaction pointer no longer describes its token.
	ok = ok && (token.value[0] != 'a' || token.value[1] != 'b' ||
				token.value[2] != 'c');
	// The copy still does.
	ok = ok && fun_string_compare(copy, "abc") == 0;

	print_test_result("streaming compaction invalidates value pointers", ok);
}

// === State initialisation and path guards ===

// Fills a caller-owned state's object representation with 0xFF so any field a
// call forgets to initialise starts out non-zero.
static void poison_state(FunJsonState *state)
{
	unsigned char *bytes = (unsigned char *)state;
	for (size_t i = 0; i < sizeof(*state); i++)
		bytes[i] = 0xFF;
}

static void test_query_unterminated_string(void)
{
	char data[] = "{\"a\":\"unterminated";
	uint64_t length = sizeof(data) - 1;

	FunJsonToken token;
	ErrorResult first = fun_json_query(data, length, "a", &token);
	ErrorResult second = fun_json_query(data, length, "a", &token);

	int ok = fun_error_is_error(first) &&
			 first.code == ERROR_CODE_JSON_UNTERMINATED_STRING &&
			 fun_error_is_error(second) &&
			 second.code == ERROR_CODE_JSON_UNTERMINATED_STRING;

	print_test_result("non-streaming scan reports unterminated string", ok);
}

// fun_json_query, the two array extractors and fun_json_for_each also fabricate
// their state internally; these cases exercise that initialisation but are not
// a portable negative control, because the slot is stack memory the caller
// cannot poison without MSAN. The deterministic controls are the poisoned
// fun_json_init_at_path case below and the colon-less member test, where the
// caller owns the state.
static void test_fabricated_state_unterminated_string(void)
{
	char array[] = "{\"a\":[\"unterminated";
	uint64_t array_length = sizeof(array) - 1;

	char buffer[64];
	uint64_tResult strings = fun_json_query_string_array(
		array, array_length, "a", buffer, sizeof(buffer));

	int64_t numbers[4];
	uint64_tResult ints =
		fun_json_query_int_array(array, array_length, "a", numbers, 4);

	int64_t objects = 0;
	ErrorResult each =
		fun_json_for_each(array, array_length, "a", count_objects, &objects);

	int ok = fun_error_is_error(strings.error) &&
			 strings.error.code == ERROR_CODE_JSON_UNTERMINATED_STRING &&
			 fun_error_is_error(ints.error) &&
			 ints.error.code == ERROR_CODE_JSON_UNTERMINATED_STRING &&
			 fun_error_is_error(each) &&
			 each.code == ERROR_CODE_JSON_UNTERMINATED_STRING;

	// Poisoned caller-owned state that reaches fun_json_init_at_path's own
	// initialisation: the scan stops at the array start, and the drain then
	// hits the unterminated string at the array's second element.
	char value[] = "{\"a\":[1,\"x";
	FunJsonState state;
	uint64_t base = 0;
	poison_state(&state);
	ErrorResult path = fun_json_init_at_path(&state, value, 11, "a", &base);
	ok = ok && !fun_error_is_error(path);

	if (!fun_error_is_error(path)) {
		StreamLog log;
		stream_log_reset(&log);
		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		ErrorResult err = stream_drain(&state, &log, &stop);
		// The non-streaming state reports the error, never an INCOMPLETE
		// token from a dirty streaming flag.
		ok = ok && fun_error_is_error(err) &&
			 err.code == ERROR_CODE_JSON_UNTERMINATED_STRING;
	}

	print_test_result("fabricated states report unterminated string", ok);
}

// A member value without a colon must be rejected no matter what the caller's
// state held at that depth before, and one-shot and chunked parses must agree.
static void test_object_value_init_rejects_missing_colon(void)
{
	char data[] = "{\"x\"\"v\"}";
	uint64_t length = sizeof(data) - 1;

	// Poisoned fresh state.
	FunJsonState state;
	poison_state(&state);
	fun_json_init(&state, data, length);

	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	ErrorResult err = stream_drain(&state, &log, &stop);
	bool parsed_error = fun_error_is_error(err) &&
						(err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN ||
						 err.code == ERROR_CODE_JSON_MISSING_COLON);
	int ok = parsed_error;

	// A state that previously parsed a different document ending inside an
	// object value leaves _expecting_value[1] set.
	char previous[] = "{\"a\":";
	FunJsonState reused;
	fun_json_init(&reused, previous, sizeof(previous) - 1);
	stream_log_reset(&log);
	(void)stream_drain(&reused, &log, &stop);
	fun_json_init(&reused, data, length);
	stream_log_reset(&log);
	ErrorResult reused_err = stream_drain(&reused, &log, &stop);
	ok = ok && parsed_error && fun_error_is_error(reused_err) &&
		 reused_err.code == err.code;

	// The same document fed in 3-byte chunks reports the same error.
	char window[16];
	FunJsonState streaming;
	poison_state(&streaming);
	fun_json_init(&streaming, window, 0);

	bool chunk_error = false;
	int chunk_code = 0;
	uint64_t fed = 0;
	uint64_t win = 0;
	while (fed < length && !chunk_error) {
		uint64_t take = length - fed < 3 ? length - fed : 3;
		stream_copy_bytes(window + win, data + fed, take);
		win += take;
		fed += take;
		fun_json_feed(&streaming, win);

		StreamLog chunk_log;
		stream_log_reset(&chunk_log);
		FunJsonTokenType chunk_stop = FUN_JSON_INCOMPLETE;
		ErrorResult chunk_err =
			stream_drain(&streaming, &chunk_log, &chunk_stop);
		if (fun_error_is_error(chunk_err)) {
			chunk_error = true;
			chunk_code = chunk_err.code;
		} else {
			win = fun_json_compact(&streaming).value;
		}
	}
	ok = ok && parsed_error && chunk_error && chunk_code == err.code;

	print_test_result("object value state rejects a missing colon", ok);
}

// Containers write the per-depth slots at their own depth, so object-level
// tokens report array_index 0 even from a poisoned state, while array elements
// keep their real indexes.
static void test_object_array_index_is_zero(void)
{
	char data[] = "{\"a\":[7,8],\"b\":{\"c\":9},\"d\":\"x\"}";
	FunJsonState state;
	poison_state(&state);
	fun_json_init(&state, data, sizeof(data) - 1);

	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	ErrorResult err = stream_drain(&state, &log, &stop);
	int ok = !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END;

	bool object_indexes_zero = true;
	bool element_indexes_match = true;
	bool saw_key = false;
	bool saw_string = false;
	bool saw_number = false;
	bool saw_object_start = false;
	bool saw_object_end = false;
	uint64_t elements = 0;
	for (uint64_t i = 0; i < log.count; i++) {
		if (!log.parent_is_array[i]) {
			if (log.array_index[i] != 0)
				object_indexes_zero = false;
			if (log.type[i] == FUN_JSON_KEY)
				saw_key = true;
			if (log.type[i] == FUN_JSON_STRING)
				saw_string = true;
			if (log.type[i] == FUN_JSON_NUMBER)
				saw_number = true;
			if (log.type[i] == FUN_JSON_OBJECT_START)
				saw_object_start = true;
			if (log.type[i] == FUN_JSON_OBJECT_END)
				saw_object_end = true;
			continue;
		}
		// Array-level tokens: only the numbers are elements.
		if (log.type[i] != FUN_JSON_NUMBER)
			continue;
		if (log.array_index[i] != elements)
			element_indexes_match = false;
		elements++;
	}

	ok = ok && object_indexes_zero && element_indexes_match && elements == 2 &&
		 saw_key && saw_string && saw_number && saw_object_start &&
		 saw_object_end;
	print_test_result("object tokens report a zero array_index", ok);
}

// A document deeper than FUN_JSON_MAX_DEPTH must be rejected without leaving
// _depth past the per-depth arrays, so a further call stays in bounds.
static void test_nesting_depth_limit(void)
{
	uint64_t document_depth = 40;
	char data[2 * 40 + 1];
	for (uint64_t i = 0; i < document_depth; i++) {
		data[i] = '[';
		data[document_depth + i] = ']';
	}

	FunJsonState state;
	poison_state(&state);
	fun_json_init(&state, data, document_depth * 2);

	FunJsonToken token;
	uint64_t arrays = 0;
	ErrorResult err = ERROR_RESULT_NO_ERROR;
	while (1) {
		err = fun_json_next(&state, &token);
		if (fun_error_is_error(err) || token.type != FUN_JSON_ARRAY_START)
			break;
		arrays++;
	}

	int ok = fun_error_is_error(err) &&
			 err.code == ERROR_CODE_JSON_NESTING_TOO_DEEP;
	ok = ok && arrays == FUN_JSON_MAX_DEPTH;
	ok = ok && state._depth <= FUN_JSON_MAX_DEPTH;

	// The failed state is still safe to advance: it reports an error rather
	// than crashing, and the depth stays inside the per-depth arrays.
	err = fun_json_next(&state, &token);
	ok = ok && fun_error_is_error(err) && state._depth <= FUN_JSON_MAX_DEPTH;

	print_test_result("nesting depth limit keeps _depth in bounds", ok);
}

static void test_init_at_path_guards(void)
{
	FunJsonState state;
	uint64_t base = 0;
	int ok = 1;

	// Whitespace-only window with a non-empty path: the cursor guard must
	// fire before _data[_pos] is read. The byte behind _len is '{', so a
	// missing guard would read it, treat the document as an object and fail
	// later with ERROR_CODE_JSON_PATH_NOT_FOUND instead of the parse error.
	char whitespace_brace[] = "   {";
	state._data = whitespace_brace;
	state._pos = 777;
	state._len = 777;
	state._depth = 0;
	base = 999;
	ErrorResult err =
		fun_json_init_at_path(&state, whitespace_brace, 3, "a", &base);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PARSE_ERROR;
	// No token, base depth or state field was produced.
	ok = ok && base == 999;
	ok = ok && state._pos == 777 && state._len == 777 && state._depth == 0;

	// Same discriminator with '[' behind the window end.
	char whitespace_bracket[] = "  [";
	state._data = whitespace_bracket;
	state._pos = 777;
	state._len = 777;
	state._depth = 0;
	base = 999;
	err = fun_json_init_at_path(&state, whitespace_bracket, 2, "a", &base);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && base == 999;
	ok = ok && state._pos == 777 && state._len == 777 && state._depth == 0;
	ok = ok && state._depth <= FUN_JSON_MAX_DEPTH;

	// Empty path over an empty document.
	char empty[] = "";
	state._depth = 0;
	err = fun_json_init_at_path(&state, empty, 0, "", &base);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PATH_NOT_FOUND;

	// Empty path over a whitespace-only document.
	char whitespace[] = "   ";
	state._depth = 0;
	err = fun_json_init_at_path(&state, whitespace, 3, "", &base);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	ok = ok && state._depth <= FUN_JSON_MAX_DEPTH;

	// Empty path over top-level scalars leaves _depth at 0.
	char number[] = "42";
	state._depth = 0;
	err = fun_json_init_at_path(&state, number, 2, "", &base);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PATH_NOT_FOUND && state._depth == 0;

	char string[] = "\"x\"";
	state._depth = 0;
	err = fun_json_init_at_path(&state, string, 3, "", &base);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PATH_NOT_FOUND && state._depth == 0;

	char literal[] = "true";
	state._depth = 0;
	err = fun_json_init_at_path(&state, literal, 4, "", &base);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PATH_NOT_FOUND && state._depth == 0;

	// Malformed document with an empty path: an error, never NO_ERROR with a
	// corrupted depth.
	char malformed[] = "1]";
	state._depth = 0;
	err = fun_json_init_at_path(&state, malformed, 2, "", &base);
	ok = ok && fun_error_is_error(err) && state._depth <= FUN_JSON_MAX_DEPTH;

	// A valid path on a non-empty document still succeeds and lands inside
	// the target container.
	char document[] = "{\"apps\":{\"restic\":{\"listen\":1}}}";
	state._depth = 0;
	err = fun_json_init_at_path(&state, document, sizeof(document) - 1, "apps",
								&base);
	ok = ok && !fun_error_is_error(err) && state._depth <= FUN_JSON_MAX_DEPTH;
	FunJsonToken token;
	ok = ok && !fun_error_is_error(fun_json_next(&state, &token)) &&
		 token.type == FUN_JSON_OBJECT_START;

	print_test_result("fun_json_init_at_path boundary guards", ok);
}

int main(void)
{
	fun_console_write_line("=== JSON Module Tests ===");
	fun_console_write_line("");

	test_init_null();
	test_init_empty();
	test_init_valid();
	test_simple_object();
	test_nested_array();
	test_string_value();
	test_integer_value();
	test_negative_number();
	test_float_number();
	test_literals();
	test_string_escapes();
	test_unicode_escape();
	test_error_unterminated_string();
	test_error_invalid_number();
	test_error_unexpected_token();
	test_extract_int();
	test_extract_double();
	test_extract_bool();
	test_is_null();
	test_copy_string();
	test_query_string();
	test_query_deep_string();
	test_query_path_not_found();
	test_query_string_combinator();
	test_int_array();
	test_double_array();
	test_string_array();
	test_empty_array();
	test_init_at_path();
	test_skip_value();
	test_next_at();
	test_find_key();
	test_query_idempotent();
	test_token_value_equals();
	test_for_each();
	test_for_each_objects();
	test_for_each_empty();
	test_stream_chunked_equivalence();
	test_stream_compaction_small_chunks();
	test_stream_compaction_caller_protocol();
	test_stream_exponent_numbers();
	test_repeated_colon_rejected();
	test_stream_compact_nothing_to_retain();
	test_stream_compact_null_state();
	test_stream_compact_pending_token();
	test_stream_pending_token_at_offset_zero();
	test_stream_input_exhausted_with_pending();
	test_stream_pending_marker_cleared_on_resume();
	test_stream_array_index_after_rollback();
	test_stream_compaction_invalidates_values();
	test_query_unterminated_string();
	test_fabricated_state_unterminated_string();
	test_object_value_init_rejects_missing_colon();
	test_object_array_index_is_zero();
	test_nesting_depth_limit();
	test_init_at_path_guards();

	fun_console_write_line("");
	fun_console_write("Results: ");
	char num_buf[32];
	fun_string_from_int(tests_passed, 10, num_buf, sizeof(num_buf));
	fun_console_write(num_buf);
	fun_console_write(" passed, ");
	fun_string_from_int(tests_failed, 10, num_buf, sizeof(num_buf));
	fun_console_write(num_buf);
	fun_console_write(" failed, ");
	int total = tests_passed + tests_failed;
	fun_string_from_int(total, 10, num_buf, sizeof(num_buf));
	fun_console_write(num_buf);
	fun_console_write_line(" total");
	return tests_failed > 0 ? 1 : 0;
}
