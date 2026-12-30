#include "fundamental/json/json.h"
#include "fundamental/string/string.h"
#include "fundamental/memory/memory.h"
#include "fundamental/console/console.h"
#include "fundamental/timing/timing.h"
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
	// Raw-span contract: length is the raw byte count between the quotes,
	// with escapes intact.
	char data[] = "\"he\\\"llo\"";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	ErrorResult r = fun_json_next(&state, &t);
	int ok =
		(!fun_error_is_error(r) && t.type == FUN_JSON_STRING && t.length == 7 &&
		 fun_memory_compare((Memory)t.value, (Memory) "he\\\"llo", 7).value ==
			 0);

	char data2[] = "\"a\\\\b\"";
	fun_json_init(&state, data2, fun_string_length(data2));
	r = fun_json_next(&state, &t);
	ok = ok && !fun_error_is_error(r) && t.type == FUN_JSON_STRING &&
		 t.length == 4 &&
		 fun_memory_compare((Memory)t.value, (Memory) "a\\\\b", 4).value == 0;

	char data3[] = "\"line\\nbreak\"";
	fun_json_init(&state, data3, fun_string_length(data3));
	r = fun_json_next(&state, &t);
	ok = ok && !fun_error_is_error(r) && t.type == FUN_JSON_STRING &&
		 t.length == 11 &&
		 fun_memory_compare((Memory)t.value, (Memory) "line\\nbreak", 11)
				 .value == 0;

	char data4[] = "\"col1\\tcol2\"";
	fun_json_init(&state, data4, fun_string_length(data4));
	r = fun_json_next(&state, &t);
	ok =
		ok && !fun_error_is_error(r) && t.type == FUN_JSON_STRING &&
		t.length == 10 &&
		fun_memory_compare((Memory)t.value, (Memory) "col1\\tcol2", 10).value ==
			0;

	print_test_result("fun_json_next string escapes", ok);
}

static void test_unicode_escape(void)
{
	char data[] = "\"\\u0041\"";
	FunJsonState state;
	fun_json_init(&state, data, fun_string_length(data));

	FunJsonToken t;
	ErrorResult r = fun_json_next(&state, &t);

	int ok =
		(!fun_error_is_error(r) && t.type == FUN_JSON_STRING && t.length == 6 &&
		 fun_memory_compare((Memory)t.value, (Memory) "\\u0041", 6).value == 0);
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
	ErrorResult path = fun_json_init_at_path(&state, value, 10, "a", &base);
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

// === Strict string validation and decoding ===

static bool bytes_equal(const char *a, const char *b, uint64_t length)
{
	return fun_memory_compare((Memory)a, (Memory)b, (size_t)length).value == 0;
}

static const char SENTINEL_FILL[17] = "ZZZZZZZZZZZZZZZZ";

static void fill_sentinel(char *buffer, uint64_t size)
{
	(void)fun_memory_copy((Memory)SENTINEL_FILL, (Memory)buffer, (size_t)size);
}

static bool sentinel_intact(const char *buffer, uint64_t size)
{
	return fun_memory_compare((Memory)buffer, (Memory)SENTINEL_FILL,
							  (size_t)size)
			   .value == 0;
}

static ErrorResult parse_root_string(const char *document, char *buffer,
									 uint64_t capacity, FunJsonToken *token)
{
	uint64_t len = fun_string_length(document);
	if (len > capacity)
		return ERROR_RESULT_BUFFER_TOO_SMALL;
	stream_copy_bytes(buffer, document, len);
	FunJsonState state;
	ErrorResult err = fun_json_init(&state, buffer, len);
	if (fun_error_is_error(err))
		return err;
	return fun_json_next(&state, token);
}

static ErrorResult decode_document_string(const char *document, char *out,
										  uint64_t out_size)
{
	char buffer[128];
	FunJsonToken token;
	ErrorResult err =
		parse_root_string(document, buffer, sizeof(buffer), &token);
	if (fun_error_is_error(err))
		return err;
	if (token.type != FUN_JSON_STRING)
		return ERROR_RESULT_JSON_TYPE_MISMATCH;
	return fun_json_token_copy_string(&token, out, out_size);
}

static ErrorResult oneshot_drain_error(const char *document, uint64_t length,
									   StreamLog *log)
{
	char buffer[512];
	if (length > sizeof(buffer))
		return ERROR_RESULT_BUFFER_TOO_SMALL;
	stream_copy_bytes(buffer, document, length);
	FunJsonState state;
	ErrorResult err = fun_json_init(&state, buffer, length);
	if (fun_error_is_error(err))
		return err;
	StreamLog local;
	if (log == NULL)
		log = &local;
	stream_log_reset(log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	return stream_drain(&state, log, &stop);
}

static int oneshot_error_code(const char *document, uint64_t length)
{
	StreamLog log;
	ErrorResult err = oneshot_drain_error(document, length, &log);
	return fun_error_is_error(err) ? err.code : 0;
}

static bool root_code_is(const char *document, int expected)
{
	return oneshot_error_code(document, fun_string_length(document)) ==
		   expected;
}

static int validate_code(const char *document, uint64_t length)
{
	ErrorResult err = fun_json_validate(document, length);
	return fun_error_is_error(err) ? err.code : 0;
}

static bool validate_string_is(const char *document, int expected)
{
	return validate_code(document, fun_string_length(document)) == expected;
}

static ErrorResult stream_prefix_error_code(const char *prefix,
											uint64_t prefix_len)
{
	char window[256];
	if (prefix_len > sizeof(window))
		return ERROR_RESULT_BUFFER_TOO_SMALL;
	stream_copy_bytes(window, prefix, prefix_len);
	FunJsonState state;
	ErrorResult err = fun_json_init(&state, window, 0);
	if (fun_error_is_error(err))
		return err;
	err = fun_json_feed(&state, prefix_len);
	if (fun_error_is_error(err))
		return err;
	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_TOKEN_END;
	return stream_drain(&state, &log, &stop);
}

static ErrorResult stream_chunked_error_log(const char *document,
											uint64_t length, uint64_t chunk,
											StreamLog *log)
{
	char window[512];
	uint64_t win = 0;
	FunJsonState state;
	ErrorResult err = fun_json_init(&state, window, 0);
	if (fun_error_is_error(err))
		return err;
	stream_log_reset(log);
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
		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		err = stream_drain(&state, log, &stop);
		if (fun_error_is_error(err))
			return err;
		win = fun_json_compact(&state).value;
	}
	return ERROR_RESULT_NO_ERROR;
}

static bool stream_split_matches(const char *document, uint64_t length,
								 uint64_t split, const StreamLog *base)
{
	char window[512];
	if (length > sizeof(window))
		return false;
	stream_copy_bytes(window, document, split);
	FunJsonState state;
	if (fun_error_is_error(fun_json_init(&state, window, 0)))
		return false;
	if (fun_error_is_error(fun_json_feed(&state, split)))
		return false;
	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_TOKEN_END;
	if (fun_error_is_error(stream_drain(&state, &log, &stop)))
		return false;
	if (stop != FUN_JSON_INCOMPLETE)
		return false;
	stream_copy_bytes(window + split, document + split, length - split);
	if (fun_error_is_error(fun_json_feed(&state, length)))
		return false;
	if (fun_error_is_error(stream_drain(&state, &log, &stop)))
		return false;
	if (stop != FUN_JSON_TOKEN_END)
		return false;
	return stream_log_equal(base, &log);
}

static bool stream_all_splits_match(const char *document, uint64_t length,
									const uint64_t *splits, uint64_t count)
{
	StreamLog base;
	if (!stream_parse_oneshot(document, length, &base))
		return false;
	bool ok = true;
	for (uint64_t i = 0; i < count; i++) {
		bool matched = stream_split_matches(document, length, splits[i], &base);
		if (!matched)
			ok = false;
	}
	return ok;
}

static void test_strict_string_allowed_and_invalid_escapes(void)
{
	static const char allowed[] = "\"a\\\"b\\\\c\\/d\\b\\f\\n\\r\\t\\u0041\"";
	static const char expected_raw[] = "a\\\"b\\\\c\\/d\\b\\f\\n\\r\\t\\u0041";
	char buffer[128];
	FunJsonToken t;
	ErrorResult r = parse_root_string(allowed, buffer, sizeof(buffer), &t);
	int ok = !fun_error_is_error(r) && t.type == FUN_JSON_STRING &&
			 t.length == 26 && bytes_equal(t.value, expected_raw, 26);

	ok = ok && root_code_is("\"a\\qb\"", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && root_code_is("\"a\\xb\"", ERROR_CODE_JSON_PARSE_ERROR);
	print_test_result("strict string allowed and invalid escapes", ok);
}

static void test_strict_string_unicode_escapes(void)
{
	int ok = 1;
	ok = ok && root_code_is("\"\\u12G4\"", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && root_code_is("\"\\u12\\\"4\"", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && root_code_is("\"\\u12\"", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && oneshot_error_code("\"\\u12", fun_string_length("\"\\u12")) ==
				   ERROR_CODE_JSON_UNTERMINATED_STRING;
	ok = ok && root_code_is("\"\\uDC00\"", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && root_code_is("\"\\uD800\"", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && root_code_is("\"\\uD800\\u0041\"", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && root_code_is("\"\\uD800x\"", ERROR_CODE_JSON_PARSE_ERROR);

	char buffer[64];
	FunJsonToken t;
	ErrorResult r =
		parse_root_string("\"\\uD83D\\uDE00\"", buffer, sizeof(buffer), &t);
	ok = ok && !fun_error_is_error(r) && t.type == FUN_JSON_STRING &&
		 t.length == 12 && bytes_equal(t.value, "\\uD83D\\uDE00", 12);
	print_test_result("strict string unicode escapes and surrogates", ok);
}

static void test_strict_string_control_and_utf8(void)
{
	int ok = 1;
	char c01[] = "\"a\x01"
				 "b\"";
	char c09[] = "\"a\tb\"";
	char c0a[] = "\"a\nb\"";
	ok = ok && oneshot_error_code(c01, sizeof(c01) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && oneshot_error_code(c09, sizeof(c09) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && oneshot_error_code(c0a, sizeof(c0a) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;

	char u80[] = "\"a\x80"
				 "b\"";
	char uff[] = "\"a\xFF"
				 "b\"";
	char overlong[] = "\"\xC0\xAF\"";
	char surrogate[] = "\"\xED\xA0\x80\"";
	char too_high[] = "\"\xF4\x90\x80\x80\"";
	char truncated[] = "\"\xC3\"";
	ok = ok && oneshot_error_code(u80, sizeof(u80) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && oneshot_error_code(uff, sizeof(uff) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && oneshot_error_code(overlong, sizeof(overlong) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && oneshot_error_code(surrogate, sizeof(surrogate) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && oneshot_error_code(too_high, sizeof(too_high) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && oneshot_error_code(truncated, sizeof(truncated) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;

	char buffer[64];
	FunJsonToken t;
	char hello_utf[] = "\"h\xC3\xA9"
					   "llo\"";
	ErrorResult r = parse_root_string(hello_utf, buffer, sizeof(buffer), &t);
	ok = ok && !fun_error_is_error(r) && t.type == FUN_JSON_STRING &&
		 t.length == 6 &&
		 bytes_equal(t.value,
					 "h\xC3\xA9"
					 "llo",
					 6);

	char euro[] = "\"\xE2\x82\xAC\"";
	r = parse_root_string(euro, buffer, sizeof(buffer), &t);
	ok = ok && !fun_error_is_error(r) && t.type == FUN_JSON_STRING &&
		 t.length == 3 && bytes_equal(t.value, "\xE2\x82\xAC", 3);

	char emoji[] = "\"\xF0\x9F\x98\x80\"";
	r = parse_root_string(emoji, buffer, sizeof(buffer), &t);
	ok = ok && !fun_error_is_error(r) && t.type == FUN_JSON_STRING &&
		 t.length == 4 && bytes_equal(t.value, "\xF0\x9F\x98\x80", 4);

	print_test_result("strict string control bytes and UTF-8", ok);
}

static void test_strict_string_keys(void)
{
	int ok = 1;
	char key_control[] = "{\"a\x01"
						 "b\":1}";
	char key_utf[] = "{\"\xFF\":1}";
	ok = ok && root_code_is("{\"a\\q\":1}", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && oneshot_error_code(key_control, sizeof(key_control) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && oneshot_error_code(key_utf, sizeof(key_utf) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	print_test_result("strict KEY validation", ok);
}

static void test_unterminated_invalid_byte_wins(void)
{
	char value[] = "{\"a\":[1,\"x";
	uint64_t invalid_length = sizeof(value);
	StreamLog log;
	ErrorResult err = oneshot_drain_error(value, invalid_length, &log);
	int ok = fun_error_is_error(err) && err.code == ERROR_CODE_JSON_PARSE_ERROR;
	ErrorResult valid_prefix = fun_json_validate(value, invalid_length - 1);
	ok = ok && fun_error_is_error(valid_prefix) &&
		 valid_prefix.code == ERROR_CODE_JSON_UNTERMINATED_STRING;
	ErrorResult invalid = fun_json_validate(value, invalid_length);
	ok = ok && fun_error_is_error(invalid) &&
		 invalid.code == ERROR_CODE_JSON_PARSE_ERROR;

	FunJsonState state;
	uint64_t base = 0;
	poison_state(&state);
	ErrorResult path =
		fun_json_init_at_path(&state, value, invalid_length, "a", &base);
	ok = ok && !fun_error_is_error(path);
	if (!fun_error_is_error(path)) {
		StreamLog path_log;
		stream_log_reset(&path_log);
		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		ErrorResult path_err = stream_drain(&state, &path_log, &stop);
		ok = ok && fun_error_is_error(path_err) &&
			 path_err.code == ERROR_CODE_JSON_PARSE_ERROR;
	}

	char control[] = "\"a\x01"
					 "b";
	ok = ok && oneshot_error_code(control, sizeof(control) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	print_test_result("unterminated string invalid byte wins", ok);
}

static const char ESCAPED_STREAM_DOC[] =
	"{\"esc\":\"a\\\"b\\\\c\\/d\\b\\f\\n\\r\\t\\u0041\","
	"\"pair\":\"\\uD83D\\uDE00\","
	"\"utf\":\"h\xC3\xA9llo\xE2\x82\xAC\xF0\x9F\x98\x80\"}";

static void test_stream_string_escaped_equivalence(void)
{
	uint64_t length = sizeof(ESCAPED_STREAM_DOC) - 1;
	StreamLog base;
	StreamLog chunked;
	static const uint64_t stream_sizes[] = { 1, 2, 3, 5, 7 };
	static const uint64_t compact_sizes[] = { 4, 8 };
	int ok = stream_parse_oneshot(ESCAPED_STREAM_DOC, length, &base) ? 1 : 0;

	for (uint64_t i = 0; i < sizeof(stream_sizes) / sizeof(stream_sizes[0]);
		 i++) {
		bool matched = stream_parse_chunked(ESCAPED_STREAM_DOC, length,
											stream_sizes[i], length, false,
											&chunked, NULL);
		if (matched)
			matched = stream_log_equal(&base, &chunked);
		if (!matched)
			ok = 0;
	}
	for (uint64_t i = 0; i < sizeof(compact_sizes) / sizeof(compact_sizes[0]);
		 i++) {
		bool matched = stream_parse_chunked(ESCAPED_STREAM_DOC, length,
											compact_sizes[i], length, true,
											&chunked, NULL);
		if (matched)
			matched = stream_log_equal(&base, &chunked);
		if (!matched)
			ok = 0;
	}
	print_test_result("streaming escaped strings match one-shot", ok);
}

static void test_stream_string_split_positions(void)
{
	int ok = 1;
	static const char simple_escape[] = "\"a\\nb\"";
	static const uint64_t simple_splits[] = { 2, 3, 4, 5 };
	ok = ok && stream_all_splits_match(simple_escape, sizeof(simple_escape) - 1,
									   simple_splits, 4);

	static const char unicode_escape[] = "\"\\u0041\"";
	static const uint64_t unicode_splits[] = { 2, 3, 5, 6 };
	ok = ok &&
		 stream_all_splits_match(unicode_escape, sizeof(unicode_escape) - 1,
								 unicode_splits, 4);

	static const char surrogate_pair[] = "\"\\uD83D\\uDE00\"";
	static const uint64_t surrogate_splits[] = { 2, 6, 7, 8, 9, 11 };
	ok = ok &&
		 stream_all_splits_match(surrogate_pair, sizeof(surrogate_pair) - 1,
								 surrogate_splits, 6);

	static const char utf8_two[] = "\"\xC3\xA9\"";
	static const uint64_t two_splits[] = { 2 };
	ok = ok &&
		 stream_all_splits_match(utf8_two, sizeof(utf8_two) - 1, two_splits, 1);

	static const char utf8_three[] = "\"\xE2\x82\xAC\"";
	static const uint64_t three_splits[] = { 2, 3 };
	ok = ok && stream_all_splits_match(utf8_three, sizeof(utf8_three) - 1,
									   three_splits, 2);

	static const char utf8_four[] = "\"\xF0\x9F\x98\x80\"";
	static const uint64_t four_splits[] = { 2, 3, 4 };
	ok = ok && stream_all_splits_match(utf8_four, sizeof(utf8_four) - 1,
									   four_splits, 3);

	print_test_result("streaming string splits yield incomplete", ok);
}

static void test_stream_string_unterminated_and_invalid(void)
{
	static const char prefix[] = "{\"a\":\"abc";
	uint64_t prefix_len = sizeof(prefix) - 1;
	char window[32];
	stream_copy_bytes(window, prefix, prefix_len);
	FunJsonState state;
	ErrorResult err = fun_json_init(&state, window, 0);
	int ok = !fun_error_is_error(err);
	err = fun_json_feed(&state, prefix_len);
	ok = ok && !fun_error_is_error(err);

	FunJsonToken token;
	err = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(err) && token.type == FUN_JSON_OBJECT_START;
	err = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(err) && token.type == FUN_JSON_KEY;
	err = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(err) && token.type == FUN_JSON_INCOMPLETE &&
		 state._pending;
	for (int i = 0; i < 3; i++) {
		err = fun_json_next(&state, &token);
		ok = ok && !fun_error_is_error(err) &&
			 token.type == FUN_JSON_INCOMPLETE && state._pending;
	}

	stream_copy_bytes(window + prefix_len, "\"}", 2);
	err = fun_json_feed(&state, prefix_len + 2);
	ok = ok && !fun_error_is_error(err);
	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	err = stream_drain(&state, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END &&
		 log.count == 2 && log.type[0] == FUN_JSON_STRING &&
		 log.length[0] == 3 && bytes_equal(log.value[0], "abc", 3) &&
		 log.type[1] == FUN_JSON_OBJECT_END;

	char invalid_escape_prefix[] = "[\"a\\q";
	ErrorResult invalid_escape = stream_prefix_error_code(
		invalid_escape_prefix, sizeof(invalid_escape_prefix) - 1);
	ok = ok && fun_error_is_error(invalid_escape) &&
		 invalid_escape.code == ERROR_CODE_JSON_PARSE_ERROR;

	char invalid_control_prefix[] = "[\"a\x01";
	ErrorResult invalid_control = stream_prefix_error_code(
		invalid_control_prefix, sizeof(invalid_control_prefix) - 1);
	ok = ok && fun_error_is_error(invalid_control) &&
		 invalid_control.code == ERROR_CODE_JSON_PARSE_ERROR;

	char invalid_unicode_prefix[] = "[\"\\u12G4";
	ErrorResult invalid_unicode = stream_prefix_error_code(
		invalid_unicode_prefix, sizeof(invalid_unicode_prefix) - 1);
	ok = ok && fun_error_is_error(invalid_unicode) &&
		 invalid_unicode.code == ERROR_CODE_JSON_PARSE_ERROR;

	static const char malformed_doc[] = "[\"a\\q\"]";
	uint64_t malformed_len = sizeof(malformed_doc) - 1;
	ErrorResult oneshot =
		oneshot_drain_error(malformed_doc, malformed_len, NULL);
	ok = ok && fun_error_is_error(oneshot) &&
		 oneshot.code == ERROR_CODE_JSON_PARSE_ERROR;
	for (uint64_t chunk = 1; chunk <= malformed_len; chunk++) {
		StreamLog chunk_log;
		ErrorResult chunked = stream_chunked_error_log(
			malformed_doc, malformed_len, chunk, &chunk_log);
		ok = ok && fun_error_is_error(chunked) &&
			 chunked.code == ERROR_CODE_JSON_PARSE_ERROR;
	}

	print_test_result("streaming unterminated and invalid strings", ok);
}

static void test_decoded_copy_escapes(void)
{
	char out[32];
	int ok = 1;
	ErrorResult r;

	r = decode_document_string("\"he\\\"llo\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, "he\"llo", 7);

	r = decode_document_string("\"a\\\\b\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, "a\\b", 4);

	r = decode_document_string("\"line\\nbreak\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, "line\nbreak", 11);

	r = decode_document_string("\"col1\\tcol2\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, "col1\tcol2", 10);

	r = decode_document_string("\"\\u0041\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, "A", 2);

	r = decode_document_string("\"v1.0\\\"rc\\\"\\u002d1\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, "v1.0\"rc\"-1", 11);

	static const char expected_surrogate[] = { (char)0xF0, (char)0x9F,
											   (char)0x98, (char)0x80, 0 };
	r = decode_document_string("\"\\uD83D\\uDE00\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) &&
		 bytes_equal(out, expected_surrogate, 5);

	static const char expected_slash[] = { '/', 0x08, 0x0C, 0x0D, 0 };
	r = decode_document_string("\"\\/\\b\\f\\r\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, expected_slash, 5);

	print_test_result("decoded copy escapes", ok);
}

static void test_decoded_copy_utf8_and_key(void)
{
	char out[32];
	int ok = 1;
	ErrorResult r;

	r = decode_document_string("\"h\xC3\xA9"
							   "llo\"",
							   out, sizeof(out));
	ok = ok && !fun_error_is_error(r) &&
		 bytes_equal(out,
					 "h\xC3\xA9"
					 "llo",
					 7);

	static const char euro_bytes[] = { (char)0xE2, (char)0x82, (char)0xAC, 0 };
	r = decode_document_string("\"\xE2\x82\xAC\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, euro_bytes, 4);

	static const char emoji_bytes[] = { (char)0xF0, (char)0x9F, (char)0x98,
										(char)0x80, 0 };
	r = decode_document_string("\"\xF0\x9F\x98\x80\"", out, sizeof(out));
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, emoji_bytes, 5);

	char data[] = "{\"a\\u0062\":1}";
	FunJsonState state;
	fun_json_init(&state, data, sizeof(data) - 1);
	FunJsonToken token;
	r = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(r) && token.type == FUN_JSON_OBJECT_START;
	r = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(r) && token.type == FUN_JSON_KEY &&
		 token.length == 7;
	if (!fun_error_is_error(r)) {
		r = fun_json_token_copy_string(&token, out, sizeof(out));
		ok = ok && !fun_error_is_error(r) && bytes_equal(out, "ab", 3);
	}

	print_test_result("decoded copy UTF-8 and KEY token", ok);
}

static void test_decoded_copy_buffer_fit_and_nul(void)
{
	int ok = 1;
	char buffer[64];
	FunJsonToken token;

	ErrorResult r =
		parse_root_string("\"\\u0041\"", buffer, sizeof(buffer), &token);
	ok = ok && !fun_error_is_error(r) && token.length == 6;

	char out[16];
	fill_sentinel(out, sizeof(out));
	r = decode_document_string("\"\\u0041\"", out, 2);
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, "A", 2);
	fill_sentinel(out, sizeof(out));
	r = decode_document_string("\"\\u0041\"", out, 1);
	ok = ok && fun_error_is_error(r) && r.code == ERROR_CODE_BUFFER_TOO_SMALL &&
		 sentinel_intact(out, sizeof(out));

	r = parse_root_string("\"\\uD83D\\uDE00\"", buffer, sizeof(buffer), &token);
	ok = ok && !fun_error_is_error(r) && token.length == 12;
	static const char pair_bytes[] = { (char)0xF0, (char)0x9F, (char)0x98,
									   (char)0x80, 0 };
	fill_sentinel(out, sizeof(out));
	r = decode_document_string("\"\\uD83D\\uDE00\"", out, 5);
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, pair_bytes, 5);
	fill_sentinel(out, sizeof(out));
	r = decode_document_string("\"\\uD83D\\uDE00\"", out, 4);
	ok = ok && fun_error_is_error(r) && r.code == ERROR_CODE_BUFFER_TOO_SMALL &&
		 sentinel_intact(out, sizeof(out));

	static const char nul_bytes[] = { 0x61, 0x00, 0x62, 0x00 };
	fill_sentinel(out, sizeof(out));
	r = decode_document_string("\"a\\u0000b\"", out, 4);
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, nul_bytes, 4);
	fill_sentinel(out, sizeof(out));
	r = decode_document_string("\"a\\u0000b\"", out, 3);
	ok = ok && fun_error_is_error(r) && r.code == ERROR_CODE_BUFFER_TOO_SMALL &&
		 sentinel_intact(out, sizeof(out));

	print_test_result("decoded copy buffer fit and embedded NUL", ok);
}

static void test_query_string_decodes(void)
{
	static const char mixed_doc[] = "{\"tag\":\"v1.0\\\"rc\\\"\\u002d1\"}";
	char out[16];
	fill_sentinel(out, sizeof(out));
	ErrorResult r = fun_json_query_string(
		mixed_doc, fun_string_length(mixed_doc), "tag", out, 11);
	int ok = !fun_error_is_error(r) && bytes_equal(out, "v1.0\"rc\"-1", 11);

	fill_sentinel(out, sizeof(out));
	r = fun_json_query_string(mixed_doc, fun_string_length(mixed_doc), "tag",
							  out, 10);
	ok = ok && fun_error_is_error(r) && r.code == ERROR_CODE_BUFFER_TOO_SMALL &&
		 sentinel_intact(out, sizeof(out));

	static const char unicode_doc[] = "{\"s\":\"\\u0041\"}";
	fill_sentinel(out, sizeof(out));
	r = fun_json_query_string(unicode_doc, fun_string_length(unicode_doc), "s",
							  out, 2);
	ok = ok && !fun_error_is_error(r) && bytes_equal(out, "A", 2);
	fill_sentinel(out, sizeof(out));
	r = fun_json_query_string(unicode_doc, fun_string_length(unicode_doc), "s",
							  out, 1);
	ok = ok && fun_error_is_error(r) && r.code == ERROR_CODE_BUFFER_TOO_SMALL &&
		 sentinel_intact(out, sizeof(out));

	print_test_result("fun_json_query_string decodes and checks size", ok);
}

static void test_query_string_array_decodes_and_fits(void)
{
	int ok = 1;
	char buf[16];
	uint64_tResult r;

	static const char escaped_doc[] = "{\"hosts\":[\"a\\nb\",\"\\u0041\"]}";
	static const char escaped_bytes[] = { 0x61, 0x0A, 0x62, 0x00, 0x41, 0x00 };
	r = fun_json_query_string_array(escaped_doc, fun_string_length(escaped_doc),
									"hosts", buf, sizeof(buf));
	ok = ok && !fun_error_is_error(r.error) && r.value == 2 &&
		 bytes_equal(buf, escaped_bytes, 6);

	static const char nul_doc[] = "{\"hosts\":[\"a\\u0000b\",\"c\"]}";
	static const char nul_bytes[] = { 0x61, 0x00, 0x62, 0x00, 0x63, 0x00 };
	r = fun_json_query_string_array(nul_doc, fun_string_length(nul_doc),
									"hosts", buf, sizeof(buf));
	ok = ok && !fun_error_is_error(r.error) && r.value == 2 &&
		 bytes_equal(buf, nul_bytes, 6);

	static const char fit_doc[] = "{\"hosts\":[\"ab\",\"cd\"]}";
	fill_sentinel(buf, sizeof(buf));
	r = fun_json_query_string_array(fit_doc, fun_string_length(fit_doc),
									"hosts", buf, 3);
	static const char ab_nul[] = { 0x61, 0x62, 0x00 };
	ok = ok && !fun_error_is_error(r.error) && r.value == 1 &&
		 bytes_equal(buf, ab_nul, 3) && sentinel_intact(buf + 3, 13);

	static const char stop_doc[] = "{\"hosts\":[\"abcdef\",\"x\"]}";
	char small[16];
	fill_sentinel(small, sizeof(small));
	r = fun_json_query_string_array(stop_doc, fun_string_length(stop_doc),
									"hosts", small, 4);
	ok = ok && !fun_error_is_error(r.error) && r.value == 0 &&
		 sentinel_intact(small, sizeof(small));

	static const char stop_later_doc[] = "{\"hosts\":[\"ab\",\"cdef\",\"x\"]}";
	char later[16];
	fill_sentinel(later, sizeof(later));
	r = fun_json_query_string_array(
		stop_later_doc, fun_string_length(stop_later_doc), "hosts", later, 6);
	ok = ok && !fun_error_is_error(r.error) && r.value == 1 &&
		 bytes_equal(later, ab_nul, 3) && sentinel_intact(later + 3, 13);

	static const char empty_doc[] = "{\"hosts\":[]}";
	fill_sentinel(small, sizeof(small));
	r = fun_json_query_string_array(empty_doc, fun_string_length(empty_doc),
									"hosts", small, sizeof(small));
	ok = ok && !fun_error_is_error(r.error) && r.value == 0 &&
		 sentinel_intact(small, sizeof(small));

	print_test_result("fun_json_query_string_array decodes and fits", ok);
}

// === Whole-document validation ===

static void test_validate_valid_documents(void)
{
	static const char *const docs[] = {
		"{\"a\":[1,true,null,\"x\"]}",
		" \t\n\r{\"a\":[1,true,null,\"x\"]} \n",
		"42",
		" 42 ",
		"\"x\"",
		" \t\"x\"\n",
		"true",
		" true\r\n",
		"false",
		" false ",
		"null",
		" null\t",
	};
	int ok = 1;
	for (uint64_t i = 0; i < sizeof(docs) / sizeof(docs[0]); i++) {
		uint64_t len = fun_string_length(docs[i]);
		if (validate_code(docs[i], len) != 0)
			ok = 0;
		if (validate_code(docs[i], len) != 0)
			ok = 0;
	}
	print_test_result("validation accepts valid documents idempotently", ok);
}

static void test_validate_and_iterate_nested_after_comma(void)
{
	static const char *const docs[] = {
		"[[1,2],[3]]",
		"{\"a\":[1],\"b\":[2]}",
		"{\"a\":1,\"b\":{}}",
	};
	int ok = 1;
	for (uint64_t i = 0; i < sizeof(docs) / sizeof(docs[0]); i++) {
		uint64_t len = fun_string_length(docs[i]);
		if (validate_code(docs[i], len) != 0)
			ok = 0;
		StreamLog base;
		ErrorResult err = oneshot_drain_error(docs[i], len, &base);
		if (fun_error_is_error(err))
			ok = 0;
		for (uint64_t chunk = 1; chunk <= 4; chunk++) {
			StreamLog chunked;
			bool matched = stream_parse_chunked(docs[i], len, chunk, len, false,
												&chunked, NULL);
			if (matched)
				matched = stream_log_equal(&base, &chunked);
			if (!matched)
				ok = 0;
		}
	}
	print_test_result("nested containers after comma accepted", ok);
}

static void test_validate_nulls_empty_and_bounds(void)
{
	int ok = 1;
	ErrorResult r = fun_json_validate(NULL, 0);
	ok = ok && fun_error_is_error(r) && r.code == ERROR_CODE_NULL_POINTER;
	r = fun_json_validate(NULL, 5);
	ok = ok && fun_error_is_error(r) && r.code == ERROR_CODE_NULL_POINTER;

	char data[] = "x";
	ok = ok && validate_code(data, 0) == ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && validate_string_is("", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && validate_string_is("   ", ERROR_CODE_JSON_PARSE_ERROR);
	ok = ok && validate_string_is(" \t\n\r ", ERROR_CODE_JSON_PARSE_ERROR);

	ok = ok && validate_code("42junk", 2) == 0;
	ok = ok && validate_code("\"x\"garbage", 3) == 0;
	print_test_result("validation null, empty and bounded length", ok);
}

static void test_validate_trailing_and_unclosed(void)
{
	static const char *const trailing[] = {
		"1 2", "{} []", "1]", "1:2", "true:",
	};
	static const char *const unclosed[] = {
		"{\"a\":1",
		"[1,2",
		"{\"a\"",
	};
	int ok = 1;
	for (uint64_t i = 0; i < sizeof(trailing) / sizeof(trailing[0]); i++)
		ok = ok && validate_string_is(trailing[i], ERROR_CODE_JSON_PARSE_ERROR);
	for (uint64_t i = 0; i < sizeof(unclosed) / sizeof(unclosed[0]); i++)
		ok = ok && validate_string_is(unclosed[i], ERROR_CODE_JSON_PARSE_ERROR);
	print_test_result("validation rejects trailing and unclosed content", ok);
}

static void test_validate_structural_errors(void)
{
	static const struct {
		const char *doc;
		int code;
	} cases[] = {
		{ "{\"a\":1]", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1}", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[,1]", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1,,2]", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1,]", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "{\"a\":1,}", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "{\"a\":1,,\"b\":2}", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1 2]", ERROR_CODE_JSON_MISSING_COMMA },
		{ "{\"a\":1 \"b\":2}", ERROR_CODE_JSON_MISSING_COMMA },
		{ "{\"a\" 1}", ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"x\"\"v\"}", ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\"}", ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\",1}", ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\" ,1}", ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\",}", ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\":1,\"b\",2}", ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\":1:2}", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "{\"a\"::1}", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1::2]", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1 ::2]", ERROR_CODE_JSON_UNEXPECTED_TOKEN },
	};
	int ok = 1;
	for (uint64_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		uint64_t len = fun_string_length(cases[i].doc);
		if (validate_code(cases[i].doc, len) != cases[i].code)
			ok = 0;
	}
	print_test_result("validation structural errors", ok);
}

static void test_validate_literals_numbers_strings(void)
{
	static const char *const bad_numbers[] = {
		"01", "1.", "1e", "-", "1x", "1.2.3", "1{", "1[", "1\"",
	};
	static const char *const bad_literals[] = {
		"tru",	 "nul",	   "truex", "falsehood", "true{",
		"true[", "true\"", "+1",	".5",
	};
	int ok = 1;
	for (uint64_t i = 0; i < sizeof(bad_numbers) / sizeof(bad_numbers[0]); i++)
		ok = ok &&
			 validate_string_is(bad_numbers[i], ERROR_CODE_JSON_INVALID_NUMBER);
	for (uint64_t i = 0; i < sizeof(bad_literals) / sizeof(bad_literals[0]);
		 i++)
		ok = ok && validate_string_is(bad_literals[i],
									  ERROR_CODE_JSON_UNEXPECTED_TOKEN);

	ok = ok &&
		 validate_string_is("{\"a\":\"\\q\"}", ERROR_CODE_JSON_PARSE_ERROR);
	char control[] = "{\"a\":\"x\x01"
					 "y\"}";
	char invalid_utf8[] = "{\"a\":\"\xFF\"}";
	ok = ok && validate_code(control, sizeof(control) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && validate_code(invalid_utf8, sizeof(invalid_utf8) - 1) ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && validate_string_is("\"abc", ERROR_CODE_JSON_UNTERMINATED_STRING);
	print_test_result("validation literals, numbers and strings", ok);
}

static void test_validate_nesting_limit(void)
{
	int ok = 1;
	static const char OBJECT_OPEN[] = "{\"a\":";
	uint64_t max = (uint64_t)FUN_JSON_MAX_DEPTH;

	char arrays[2 * (FUN_JSON_MAX_DEPTH + 2)];
	for (uint64_t depth = max; depth <= max + 1; depth++) {
		for (uint64_t i = 0; i < depth; i++) {
			arrays[i] = '[';
			arrays[depth + i] = ']';
		}
		int code = validate_code(arrays, depth * 2);
		if (depth == max) {
			if (code != 0)
				ok = 0;
		} else {
			if (code != ERROR_CODE_JSON_NESTING_TOO_DEEP)
				ok = 0;
		}
	}

	char objects[8 * (FUN_JSON_MAX_DEPTH + 2)];
	for (uint64_t depth = max; depth <= max + 1; depth++) {
		uint64_t pos = 0;
		for (uint64_t i = 0; i < depth; i++) {
			stream_copy_bytes(objects + pos, OBJECT_OPEN, 5);
			pos += 5;
		}
		objects[pos++] = '1';
		for (uint64_t i = 0; i < depth; i++)
			objects[pos++] = '}';
		int code = validate_code(objects, pos);
		if (depth == max) {
			if (code != 0)
				ok = 0;
		} else {
			if (code != ERROR_CODE_JSON_NESTING_TOO_DEEP)
				ok = 0;
		}
	}
	print_test_result("validation nesting limit", ok);
}

static void test_validate_non_mutation(void)
{
	static const char valid_doc[] = "{\"a\":[1,2]}";
	static const char malformed_doc[] = "{\"a\":1,]";
	char valid_copy[32];
	char malformed_copy[32];
	uint64_t valid_len = sizeof(valid_doc) - 1;
	uint64_t malformed_len = sizeof(malformed_doc) - 1;
	stream_copy_bytes(valid_copy, valid_doc, valid_len);
	stream_copy_bytes(malformed_copy, malformed_doc, malformed_len);

	int ok = 1;
	if (fun_error_is_error(fun_json_validate(valid_copy, valid_len)))
		ok = 0;
	if (fun_error_is_error(fun_json_validate(valid_copy, valid_len)))
		ok = 0;
	if (!bytes_equal(valid_copy, valid_doc, valid_len))
		ok = 0;

	ErrorResult err = fun_json_validate(malformed_copy, malformed_len);
	if (!fun_error_is_error(err))
		ok = 0;
	ErrorResult again = fun_json_validate(malformed_copy, malformed_len);
	if (!fun_error_is_error(again) || again.code != err.code)
		ok = 0;
	if (!bytes_equal(malformed_copy, malformed_doc, malformed_len))
		ok = 0;

	char token_copy[32];
	stream_copy_bytes(token_copy, valid_doc, valid_len);
	FunJsonState state;
	if (fun_error_is_error(fun_json_init(&state, token_copy, valid_len)))
		ok = 0;
	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	err = stream_drain(&state, &log, &stop);
	if (fun_error_is_error(err) || stop != FUN_JSON_TOKEN_END ||
		!bytes_equal(token_copy, valid_doc, valid_len))
		ok = 0;

	stream_copy_bytes(token_copy, malformed_doc, malformed_len);
	if (fun_error_is_error(fun_json_init(&state, token_copy, malformed_len)))
		ok = 0;
	stream_log_reset(&log);
	stop = FUN_JSON_INCOMPLETE;
	err = stream_drain(&state, &log, &stop);
	if (!fun_error_is_error(err) ||
		!bytes_equal(token_copy, malformed_doc, malformed_len))
		ok = 0;

	print_test_result("validation and tokenization do not mutate input", ok);
}

// === Strict grammar tokenization ===

static void test_next_strict_structural_oneshot_chunked(void)
{
	static const struct {
		const char *doc;
		int next_code;
		int validation_code;
	} cases[] = {
		{ "{\"a\":1]", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1}", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[,1]", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1,,2]", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1,]", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "{\"a\":1,}", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "{\"a\":1,,\"b\":2}", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "{\"a\"::1}", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "{\"a\" 1}", ERROR_CODE_JSON_MISSING_COLON,
		  ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"x\"\"v\"}", ERROR_CODE_JSON_MISSING_COLON,
		  ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\"}", ERROR_CODE_JSON_MISSING_COLON,
		  ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\",1}", ERROR_CODE_JSON_MISSING_COLON,
		  ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\" ,1}", ERROR_CODE_JSON_MISSING_COLON,
		  ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\",}", ERROR_CODE_JSON_MISSING_COLON,
		  ERROR_CODE_JSON_MISSING_COLON },
		{ "{\"a\":1,\"b\",2}", ERROR_CODE_JSON_MISSING_COLON,
		  ERROR_CODE_JSON_MISSING_COLON },
		{ "[1 2]", ERROR_CODE_JSON_MISSING_COMMA,
		  ERROR_CODE_JSON_MISSING_COMMA },
		{ "{\"a\":1 \"b\":2}", ERROR_CODE_JSON_MISSING_COMMA,
		  ERROR_CODE_JSON_MISSING_COMMA },
		{ "1:2", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_PARSE_ERROR },
		{ "true:", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_PARSE_ERROR },
		{ "{\"a\":1:2}", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1::2]", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
		{ "[1 ::2]", ERROR_CODE_JSON_UNEXPECTED_TOKEN,
		  ERROR_CODE_JSON_UNEXPECTED_TOKEN },
	};
	static const uint64_t chunks[] = { 1, 2, 3, 5 };
	int ok = 1;
	for (uint64_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		uint64_t len = fun_string_length(cases[i].doc);
		if (validate_code(cases[i].doc, len) != cases[i].validation_code)
			ok = 0;
		StreamLog base;
		ErrorResult err = oneshot_drain_error(cases[i].doc, len, &base);
		if (!fun_error_is_error(err) || err.code != cases[i].next_code)
			ok = 0;
		for (uint64_t c = 0; c < sizeof(chunks) / sizeof(chunks[0]); c++) {
			StreamLog chunk_log;
			ErrorResult chunk_err = stream_chunked_error_log(
				cases[i].doc, len, chunks[c], &chunk_log);
			if (!fun_error_is_error(chunk_err) ||
				chunk_err.code != cases[i].next_code)
				ok = 0;
			if (!stream_log_equal(&base, &chunk_log))
				ok = 0;
		}
	}

	StreamLog log;
	ErrorResult err = oneshot_drain_error("1:2", 3, &log);
	ok = ok && fun_error_is_error(err) && log.count == 1 &&
		 log.type[0] == FUN_JSON_NUMBER;
	err = oneshot_drain_error("true:", 5, &log);
	ok = ok && fun_error_is_error(err) && log.count == 1 &&
		 log.type[0] == FUN_JSON_BOOL;
	err = oneshot_drain_error("[1::2]", 6, &log);
	ok = ok && fun_error_is_error(err) && log.count == 2 &&
		 log.type[0] == FUN_JSON_ARRAY_START && log.type[1] == FUN_JSON_NUMBER;

	print_test_result("strict structural errors agree one-shot and chunked",
					  ok);
}

static void test_next_key_without_colon_eof(void)
{
	char doc[] = "{\"a\"";
	uint64_t len = sizeof(doc) - 1;
	FunJsonState state;
	FunJsonToken token;
	ErrorResult err = fun_json_init(&state, doc, len);
	int ok = !fun_error_is_error(err);
	err = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(err) && token.type == FUN_JSON_OBJECT_START;
	err = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(err) && token.type == FUN_JSON_KEY &&
		 token.length == 1 && bytes_equal(token.value, "a", 1);
	err = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(err) && token.type == FUN_JSON_TOKEN_END;

	char window[32];
	stream_copy_bytes(window, doc, len);
	FunJsonState streaming;
	err = fun_json_init(&streaming, window, 0);
	ok = ok && !fun_error_is_error(err);
	err = fun_json_feed(&streaming, len);
	ok = ok && !fun_error_is_error(err);
	StreamLog log;
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
	err = stream_drain(&streaming, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END &&
		 log.count == 2 && log.type[0] == FUN_JSON_OBJECT_START &&
		 log.type[1] == FUN_JSON_KEY;

	stream_copy_bytes(window + len, ":1}", 3);
	err = fun_json_feed(&streaming, len + 3);
	ok = ok && !fun_error_is_error(err);
	err = stream_drain(&streaming, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_TOKEN_END &&
		 log.count == 4 && log.type[2] == FUN_JSON_NUMBER &&
		 log.length[2] == 1 && bytes_equal(log.value[2], "1", 1) &&
		 log.type[3] == FUN_JSON_OBJECT_END;
	print_test_result("key without colon yields token end then resumes", ok);
}

static void test_next_trailing_comma_chunked_determinism(void)
{
	static const char *const docs[] = {
		"{\"a\":1,\"b\":2,}",
		"[1,2,]",
	};
	static const uint64_t doc1_chunks[] = { 1, 2, 4, 11, 12 };
	static const uint64_t doc2_chunks[] = { 1, 2, 4, 5, 6 };
	int ok = 1;
	for (uint64_t i = 0; i < sizeof(docs) / sizeof(docs[0]); i++) {
		uint64_t len = fun_string_length(docs[i]);
		StreamLog base;
		ErrorResult err = oneshot_drain_error(docs[i], len, &base);
		if (!fun_error_is_error(err) ||
			err.code != ERROR_CODE_JSON_UNEXPECTED_TOKEN)
			ok = 0;

		char data[32];
		stream_copy_bytes(data, docs[i], len);
		FunJsonState poisoned;
		poison_state(&poisoned);
		err = fun_json_init(&poisoned, data, len);
		if (fun_error_is_error(err))
			ok = 0;
		StreamLog poison_log;
		stream_log_reset(&poison_log);
		FunJsonTokenType stop = FUN_JSON_INCOMPLETE;
		err = stream_drain(&poisoned, &poison_log, &stop);
		if (!fun_error_is_error(err) ||
			err.code != ERROR_CODE_JSON_UNEXPECTED_TOKEN)
			ok = 0;
		if (!stream_log_equal(&base, &poison_log))
			ok = 0;

		const uint64_t *sizes = i == 0 ? doc1_chunks : doc2_chunks;
		uint64_t count = i == 0 ? sizeof(doc1_chunks) / sizeof(doc1_chunks[0]) :
								  sizeof(doc2_chunks) / sizeof(doc2_chunks[0]);
		for (uint64_t c = 0; c < count; c++) {
			StreamLog chunk_log;
			ErrorResult chunk_err =
				stream_chunked_error_log(docs[i], len, sizes[c], &chunk_log);
			if (!fun_error_is_error(chunk_err) ||
				chunk_err.code != ERROR_CODE_JSON_UNEXPECTED_TOKEN)
				ok = 0;
			if (!stream_log_equal(&base, &chunk_log))
				ok = 0;
		}
	}
	print_test_result("trailing comma determinism with poisoned state", ok);
}

// === Streaming scalar and number/literal boundaries ===

static void test_stream_root_scalar_window_end(void)
{
	static const char *const scalars[] = { "42", "true", "false", "null" };
	static const FunJsonTokenType types[] = { FUN_JSON_NUMBER, FUN_JSON_BOOL,
											  FUN_JSON_BOOL, FUN_JSON_NULL };
	static const uint64_t lengths[] = { 2, 0, 0, 0 };
	int ok = 1;
	for (uint64_t i = 0; i < sizeof(scalars) / sizeof(scalars[0]); i++) {
		uint64_t len = fun_string_length(scalars[i]);
		StreamLog base;
		if (!stream_parse_oneshot(scalars[i], len, &base) || base.count != 1 ||
			base.type[0] != types[i] || base.length[0] != lengths[i])
			ok = 0;
		if (types[i] == FUN_JSON_NUMBER) {
			if (!bytes_equal(base.value[0], "42", 2))
				ok = 0;
		} else if (base.value[0][0] != '\0') {
			ok = 0;
		}

		char window[16];
		stream_copy_bytes(window, scalars[i], len);
		FunJsonState state;
		fun_json_init(&state, window, 0);
		fun_json_feed(&state, len);
		StreamLog log;
		stream_log_reset(&log);
		FunJsonTokenType stop = FUN_JSON_TOKEN_END;
		ErrorResult err = stream_drain(&state, &log, &stop);
		if (fun_error_is_error(err) || stop != FUN_JSON_INCOMPLETE ||
			log.count != 0 || !state._pending)
			ok = 0;
		for (int r = 0; r < 2; r++) {
			FunJsonToken token;
			err = fun_json_next(&state, &token);
			if (fun_error_is_error(err) || token.type != FUN_JSON_INCOMPLETE)
				ok = 0;
		}
		window[len] = ' ';
		err = fun_json_feed(&state, len + 1);
		if (fun_error_is_error(err))
			ok = 0;
		err = stream_drain(&state, &log, &stop);
		if (fun_error_is_error(err) || stop != FUN_JSON_TOKEN_END ||
			log.count != 1 || log.type[0] != types[i] ||
			log.length[0] != lengths[i])
			ok = 0;
		if (types[i] == FUN_JSON_NUMBER) {
			if (!bytes_equal(log.value[0], "42", 2))
				ok = 0;
		} else if (log.value[0][0] != '\0') {
			ok = 0;
		}
	}
	print_test_result("root scalars at a window end stay incomplete", ok);
}

static void test_stream_number_literal_boundaries(void)
{
	int ok = 1;
	static const char *const number_boundaries[] = {
		"42 ",
		"42\t",
		"42\n",
		"42\r",
	};
	static const char *const literal_boundaries[] = {
		"true ",
		"true\t",
		"true\n",
		"true\r",
	};
	for (uint64_t i = 0;
		 i < sizeof(number_boundaries) / sizeof(number_boundaries[0]); i++) {
		StreamLog log;
		ErrorResult err =
			oneshot_drain_error(number_boundaries[i],
								fun_string_length(number_boundaries[i]), &log);
		if (fun_error_is_error(err) || log.count != 1 ||
			log.type[0] != FUN_JSON_NUMBER || log.length[0] != 2 ||
			!bytes_equal(log.value[0], "42", 2))
			ok = 0;
	}
	for (uint64_t i = 0;
		 i < sizeof(literal_boundaries) / sizeof(literal_boundaries[0]); i++) {
		StreamLog log;
		ErrorResult err =
			oneshot_drain_error(literal_boundaries[i],
								fun_string_length(literal_boundaries[i]), &log);
		if (fun_error_is_error(err) || log.count != 1 ||
			log.type[0] != FUN_JSON_BOOL || log.length[0] != 0 ||
			log.value[0][0] != '\0')
			ok = 0;
	}

	StreamLog log;
	ErrorResult err = oneshot_drain_error("[42,0]", 6, &log);
	ok = ok && !fun_error_is_error(err) && log.count == 4 &&
		 log.type[1] == FUN_JSON_NUMBER && log.length[1] == 2 &&
		 bytes_equal(log.value[1], "42", 2) && log.type[2] == FUN_JSON_NUMBER &&
		 log.length[2] == 1 && bytes_equal(log.value[2], "0", 1) &&
		 log.type[3] == FUN_JSON_ARRAY_END && log.length[3] == 0;
	err = oneshot_drain_error("[42]", 4, &log);
	ok = ok && !fun_error_is_error(err) && log.count == 3 &&
		 log.type[1] == FUN_JSON_NUMBER && log.length[1] == 2 &&
		 bytes_equal(log.value[1], "42", 2) &&
		 log.type[2] == FUN_JSON_ARRAY_END && log.length[2] == 0 &&
		 log.value[2][0] == '\0';
	err = oneshot_drain_error("{\"a\":42}", 8, &log);
	ok = ok && !fun_error_is_error(err) && log.count == 4 &&
		 log.type[2] == FUN_JSON_NUMBER && log.length[2] == 2 &&
		 bytes_equal(log.value[2], "42", 2) &&
		 log.type[3] == FUN_JSON_OBJECT_END && log.length[3] == 0 &&
		 log.value[3][0] == '\0';
	err = oneshot_drain_error("[42::2]", 7, &log);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN && log.count == 2 &&
		 log.type[0] == FUN_JSON_ARRAY_START &&
		 log.type[1] == FUN_JSON_NUMBER && log.length[1] == 2 &&
		 bytes_equal(log.value[1], "42", 2);

	err = oneshot_drain_error("[true,false]", 12, &log);
	ok = ok && !fun_error_is_error(err) && log.count == 4 &&
		 log.type[1] == FUN_JSON_BOOL && log.length[1] == 0 &&
		 log.value[1][0] == '\0' && log.type[2] == FUN_JSON_BOOL &&
		 log.length[2] == 0 && log.value[2][0] == '\0';
	err = oneshot_drain_error("[false,null]", 12, &log);
	ok = ok && !fun_error_is_error(err) && log.count == 4 &&
		 log.type[0] == FUN_JSON_ARRAY_START && log.type[1] == FUN_JSON_BOOL &&
		 log.length[1] == 0 && log.value[1][0] == '\0' &&
		 log.type[2] == FUN_JSON_NULL && log.length[2] == 0 &&
		 log.value[2][0] == '\0' && log.type[3] == FUN_JSON_ARRAY_END &&
		 log.length[3] == 0;
	err = oneshot_drain_error("[true]", 6, &log);
	ok = ok && !fun_error_is_error(err) && log.count == 3 &&
		 log.type[1] == FUN_JSON_BOOL && log.length[1] == 0 &&
		 log.value[1][0] == '\0' && log.type[2] == FUN_JSON_ARRAY_END &&
		 log.length[2] == 0;
	err = oneshot_drain_error("{\"a\":true}", 10, &log);
	ok = ok && !fun_error_is_error(err) && log.count == 4 &&
		 log.type[2] == FUN_JSON_BOOL && log.length[2] == 0 &&
		 log.value[2][0] == '\0' && log.type[3] == FUN_JSON_OBJECT_END &&
		 log.length[3] == 0;
	err = oneshot_drain_error("[true::2]", 9, &log);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN && log.count == 2 &&
		 log.type[0] == FUN_JSON_ARRAY_START && log.type[1] == FUN_JSON_BOOL &&
		 log.length[1] == 0 && log.value[1][0] == '\0';

	// Chunked [1::2] matches one-shot: NUMBER 1 then 276.
	err = oneshot_drain_error("[1::2]", 6, &log);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN && log.count == 2 &&
		 log.type[1] == FUN_JSON_NUMBER && log.length[1] == 1 &&
		 bytes_equal(log.value[1], "1", 1);
	StreamLog base = log;
	for (uint64_t chunk = 1; chunk <= 6; chunk++) {
		StreamLog chunk_log;
		ErrorResult chunk_err =
			stream_chunked_error_log("[1::2]", 6, chunk, &chunk_log);
		if (!fun_error_is_error(chunk_err) ||
			chunk_err.code != ERROR_CODE_JSON_UNEXPECTED_TOKEN)
			ok = 0;
		if (!stream_log_equal(&base, &chunk_log))
			ok = 0;
	}

	// Attached non-boundaries are invalid suffixes, one-shot and chunked,
	// with no NUMBER/BOOL token emitted.
	static const char *const bad_numbers[] = { "1{", "1[", "1\"", "1x" };
	for (uint64_t i = 0; i < sizeof(bad_numbers) / sizeof(bad_numbers[0]);
		 i++) {
		uint64_t len = fun_string_length(bad_numbers[i]);
		err = oneshot_drain_error(bad_numbers[i], len, &log);
		if (!fun_error_is_error(err) ||
			err.code != ERROR_CODE_JSON_INVALID_NUMBER || log.count != 0)
			ok = 0;
		for (uint64_t chunk = 1; chunk <= len; chunk++) {
			StreamLog chunk_log;
			ErrorResult chunk_err = stream_chunked_error_log(
				bad_numbers[i], len, chunk, &chunk_log);
			if (!fun_error_is_error(chunk_err) ||
				chunk_err.code != ERROR_CODE_JSON_INVALID_NUMBER ||
				chunk_log.count != 0)
				ok = 0;
		}
	}
	static const char *const bad_literals[] = {
		"true{",
		"true[",
		"true\"",
		"truex",
	};
	for (uint64_t i = 0; i < sizeof(bad_literals) / sizeof(bad_literals[0]);
		 i++) {
		uint64_t len = fun_string_length(bad_literals[i]);
		err = oneshot_drain_error(bad_literals[i], len, &log);
		if (!fun_error_is_error(err) ||
			err.code != ERROR_CODE_JSON_UNEXPECTED_TOKEN || log.count != 0)
			ok = 0;
		for (uint64_t chunk = 1; chunk <= len; chunk++) {
			StreamLog chunk_log;
			ErrorResult chunk_err = stream_chunked_error_log(
				bad_literals[i], len, chunk, &chunk_log);
			if (!fun_error_is_error(chunk_err) ||
				chunk_err.code != ERROR_CODE_JSON_UNEXPECTED_TOKEN ||
				chunk_log.count != 0)
				ok = 0;
		}
	}

	// truex split as "true" then "x": INCOMPLETE then 276, no BOOL token.
	char window[16];
	stream_copy_bytes(window, "true", 4);
	FunJsonState state;
	fun_json_init(&state, window, 0);
	fun_json_feed(&state, 4);
	stream_log_reset(&log);
	FunJsonTokenType stop = FUN_JSON_TOKEN_END;
	err = stream_drain(&state, &log, &stop);
	ok = ok && !fun_error_is_error(err) && stop == FUN_JSON_INCOMPLETE &&
		 log.count == 0;
	window[4] = 'x';
	fun_json_feed(&state, 5);
	err = stream_drain(&state, &log, &stop);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN && log.count == 0;

	// [1x] and [truex] at chunk boundaries: no NUMBER/BOOL token.
	static const char *const array_docs[] = { "[1x]", "[truex]" };
	static const int array_codes[] = { ERROR_CODE_JSON_INVALID_NUMBER,
									   ERROR_CODE_JSON_UNEXPECTED_TOKEN };
	for (uint64_t i = 0; i < sizeof(array_docs) / sizeof(array_docs[0]); i++) {
		uint64_t len = fun_string_length(array_docs[i]);
		err = oneshot_drain_error(array_docs[i], len, &log);
		if (!fun_error_is_error(err) || err.code != array_codes[i] ||
			log.count != 1 || log.type[0] != FUN_JSON_ARRAY_START)
			ok = 0;
		for (uint64_t chunk = 1; chunk <= len; chunk++) {
			StreamLog chunk_log;
			ErrorResult chunk_err =
				stream_chunked_error_log(array_docs[i], len, chunk, &chunk_log);
			if (!fun_error_is_error(chunk_err) ||
				chunk_err.code != array_codes[i] || chunk_log.count != 1 ||
				chunk_log.type[0] != FUN_JSON_ARRAY_START)
				ok = 0;
		}
	}
	print_test_result("number and literal boundaries and suffixes", ok);
}

// === Query validation and decoded key matching ===

static void test_query_validates_whole_document(void)
{
	int ok = 1;
	FunJsonToken token;
	char out[32];
	int64_t ints[4];
	double doubles[4];
	char strings[32];
	int64_t count = 0;

	static const char trailing[] =
		"{\"n\":1,\"s\":\"x\",\"d\":1.5,\"b\":true,"
		"\"ia\":[1],\"da\":[1.0],\"sa\":[\"a\"]} trailing";
	uint64_t tl = fun_string_length(trailing);
	ErrorResult err = fun_json_query(trailing, tl, "n", &token);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PARSE_ERROR;
	err = fun_json_query_string(trailing, tl, "s", out, sizeof(out));
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && fun_json_query_int(trailing, tl, "n").error.code ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && fun_json_query_double(trailing, tl, "d").error.code ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && fun_json_query_bool(trailing, tl, "b").error.code ==
				   ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok &&
		 fun_json_query_int_array(trailing, tl, "ia", ints, 4).error.code ==
			 ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && fun_json_query_double_array(trailing, tl, "da", doubles, 4)
					   .error.code == ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && fun_json_query_string_array(trailing, tl, "sa", strings,
										   sizeof(strings))
					   .error.code == ERROR_CODE_JSON_PARSE_ERROR;
	count = 0;
	err = fun_json_for_each(trailing, tl, "ia", count_objects, &count);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PARSE_ERROR && count == 0;

	// Malformed content after the matched path -> 276 across entry points.
	err = fun_json_query("{\"a\":1,\"bad\":}", 14, "a", &token);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	err = fun_json_query_string("{\"s\":\"x\",\"bad\":}", 16, "s", out,
								sizeof(out));
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	ok = ok && fun_json_query_int("{\"a\":1,\"bad\":}", 14, "a").error.code ==
				   ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	ok = ok &&
		 fun_json_query_double("{\"d\":1.5,\"bad\":}", 16, "d").error.code ==
			 ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	ok = ok &&
		 fun_json_query_bool("{\"b\":true,\"bad\":}", 17, "b").error.code ==
			 ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	ok = ok &&
		 fun_json_query_int_array("{\"a\":[1],\"bad\":}", 16, "a", ints, 4)
				 .error.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	ok = ok && fun_json_query_double_array("{\"a\":[1.0],\"bad\":}", 18, "a",
										   doubles, 4)
					   .error.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	ok = ok && fun_json_query_string_array("{\"a\":[\"x\"],\"bad\":}", 18, "a",
										   strings, sizeof(strings))
					   .error.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	ok = ok && fun_json_query_string_array("{\"a\":[1],\"bad\":}", 16, "a",
										   strings, sizeof(strings))
					   .error.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	count = 0;
	err = fun_json_for_each("{\"items\":[1],\"bad\":}", 20, "items",
							count_objects, &count);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN && count == 0;

	// Valid document with a missing path still reports PATH_NOT_FOUND.
	static const char valid_missing[] = "{\"a\":1}";
	uint64_t vm = fun_string_length(valid_missing);
	err = fun_json_query(valid_missing, vm, "missing", &token);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	err = fun_json_query_string(valid_missing, vm, "missing", out, sizeof(out));
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	ok = ok && fun_json_query_int(valid_missing, vm, "missing").error.code ==
				   ERROR_CODE_JSON_PATH_NOT_FOUND;
	ok = ok && fun_json_query_double(valid_missing, vm, "missing").error.code ==
				   ERROR_CODE_JSON_PATH_NOT_FOUND;
	ok = ok && fun_json_query_bool(valid_missing, vm, "missing").error.code ==
				   ERROR_CODE_JSON_PATH_NOT_FOUND;
	ok = ok && fun_json_query_int_array(valid_missing, vm, "missing", ints, 4)
					   .error.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	ok = ok &&
		 fun_json_query_double_array(valid_missing, vm, "missing", doubles, 4)
				 .error.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	ok = ok && fun_json_query_string_array(valid_missing, vm, "missing",
										   strings, sizeof(strings))
					   .error.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	count = 0;
	err =
		fun_json_for_each(valid_missing, vm, "missing", count_objects, &count);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PATH_NOT_FOUND && count == 0;

	// Malformed document with a missing path -> validation error first.
	static const char malformed_missing[] = "{\"a\":1,}";
	uint64_t mm = fun_string_length(malformed_missing);
	err = fun_json_query(malformed_missing, mm, "missing", &token);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_UNEXPECTED_TOKEN;
	ok = ok &&
		 fun_json_query_int(malformed_missing, mm, "missing").error.code ==
			 ERROR_CODE_JSON_UNEXPECTED_TOKEN;

	// Malformed content before the path.
	static const char bad_before[] = "{\"bad\":\"\\q\",\"a\":1}";
	uint64_t bb = fun_string_length(bad_before);
	err = fun_json_query(bad_before, bb, "a", &token);
	ok = ok && fun_error_is_error(err) &&
		 err.code == ERROR_CODE_JSON_PARSE_ERROR;
	ok = ok && fun_json_query_int(bad_before, bb, "a").error.code ==
				   ERROR_CODE_JSON_PARSE_ERROR;

	print_test_result("queries validate the whole document", ok);
}

static void test_query_decoded_keys(void)
{
	int ok = 1;
	FunJsonToken token;

	char escaped_key_doc[] = "{\"a\\u0062\":42}";
	uint64_t ekl = sizeof(escaped_key_doc) - 1;
	FunJsonState state;
	fun_json_init(&state, escaped_key_doc, ekl);
	ErrorResult r = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(r) && token.type == FUN_JSON_OBJECT_START;
	r = fun_json_find_key(&state, 1, "ab", &token);
	ok = ok && !fun_error_is_error(r) && token.type == FUN_JSON_NUMBER &&
		 token.length == 2 && bytes_equal(token.value, "42", 2);

	r = fun_json_query(escaped_key_doc, ekl, "ab", &token);
	ok = ok && !fun_error_is_error(r) && token.type == FUN_JSON_NUMBER &&
		 token.length == 2 && bytes_equal(token.value, "42", 2);
	r = fun_json_query(escaped_key_doc, ekl, "ac", &token);
	ok = ok && fun_error_is_error(r) &&
		 r.code == ERROR_CODE_JSON_PATH_NOT_FOUND;

	static const char nested_doc[] = "{\"outer\":{\"a\\u0062\":\"v\"}}";
	r = fun_json_query(nested_doc, fun_string_length(nested_doc), "outer.ab",
					   &token);
	ok = ok && !fun_error_is_error(r) && token.type == FUN_JSON_STRING &&
		 token.length == 1 && bytes_equal(token.value, "v", 1);

	char path_doc[] = "{\"a\\u0062\":{\"x\":1}}";
	uint64_t path_len = sizeof(path_doc) - 1;
	FunJsonState at_path;
	uint64_t base = 0;
	r = fun_json_init_at_path(&at_path, path_doc, path_len, "ab", &base);
	ok = ok && !fun_error_is_error(r) && base > 0;
	if (!fun_error_is_error(r)) {
		r = fun_json_next(&at_path, &token);
		ok = ok && !fun_error_is_error(r) &&
			 token.type == FUN_JSON_OBJECT_START;
	}

	static const char plain_doc[] = "{\"ab\":1}";
	uint64_t pl = fun_string_length(plain_doc);
	r = fun_json_query(plain_doc, pl, "a\\u0062", &token);
	ok = ok && fun_error_is_error(r) &&
		 r.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	char plain_copy[16];
	stream_copy_bytes(plain_copy, plain_doc, pl);
	r = fun_json_init_at_path(&at_path, plain_copy, pl, "a\\u0062", &base);
	ok = ok && fun_error_is_error(r) &&
		 r.code == ERROR_CODE_JSON_PATH_NOT_FOUND;

	char nul_key_doc[] = "{\"a\\u0000b\":1}";
	uint64_t nkl = sizeof(nul_key_doc) - 1;
	r = fun_json_query(nul_key_doc, nkl, "ab", &token);
	ok = ok && fun_error_is_error(r) &&
		 r.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	fun_json_init(&state, nul_key_doc, nkl);
	r = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(r);
	r = fun_json_find_key(&state, 1, "ab", &token);
	ok = ok && fun_error_is_error(r) &&
		 r.code == ERROR_CODE_JSON_PATH_NOT_FOUND;
	r = fun_json_init_at_path(&at_path, nul_key_doc, nkl, "ab", &base);
	ok = ok && fun_error_is_error(r) &&
		 r.code == ERROR_CODE_JSON_PATH_NOT_FOUND;

	print_test_result("decoded key matching in query and paths", ok);
}

static void test_token_value_equals_decoded(void)
{
	int ok = 1;
	char buffer[64];
	FunJsonToken token;

	ErrorResult r =
		parse_root_string("\"a\\u0062\"", buffer, sizeof(buffer), &token);
	ok = ok && !fun_error_is_error(r) &&
		 fun_json_token_value_equals(&token, "ab") &&
		 !fun_json_token_value_equals(&token, "a\\u0062");

	r = parse_root_string("\"v1.0\\\"rc\\\"\\u002d1\"", buffer, sizeof(buffer),
						  &token);
	ok = ok && !fun_error_is_error(r) &&
		 fun_json_token_value_equals(&token, "v1.0\"rc\"-1");

	r = parse_root_string("42", buffer, sizeof(buffer), &token);
	ok = ok && !fun_error_is_error(r) &&
		 fun_json_token_value_equals(&token, "42") &&
		 !fun_json_token_value_equals(&token, "43") &&
		 !fun_json_token_value_equals(&token, "420") &&
		 !fun_json_token_value_equals(&token, "4");

	r = parse_root_string("\"\\u0000\"", buffer, sizeof(buffer), &token);
	ok = ok && !fun_error_is_error(r) &&
		 !fun_json_token_value_equals(&token, "");
	r = parse_root_string("\"a\\u0000b\"", buffer, sizeof(buffer), &token);
	ok = ok && !fun_error_is_error(r) &&
		 !fun_json_token_value_equals(&token, "ab");

	char key_doc[] = "{\"a\\u0062\":1}";
	FunJsonState state;
	fun_json_init(&state, key_doc, sizeof(key_doc) - 1);
	r = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(r) && token.type == FUN_JSON_OBJECT_START;
	r = fun_json_next(&state, &token);
	ok = ok && !fun_error_is_error(r) && token.type == FUN_JSON_KEY &&
		 fun_json_token_value_equals(&token, "ab") &&
		 !fun_json_token_value_equals(&token, "a\\u0062");

	print_test_result("decoded token value equality", ok);
}

// === Double extraction bounds, precision and timing ===

#define DOUBLE_BITS_POS_INF 0x7ff0000000000000ULL
#define DOUBLE_BITS_NEG_INF 0xfff0000000000000ULL
#define DOUBLE_BITS_POS_ZERO 0x0000000000000000ULL
#define DOUBLE_BITS_NEG_ZERO 0x8000000000000000ULL

typedef struct {
	const char *token;
	double expected;
} DoubleLiteralCase;

typedef struct {
	const char *token;
	uint64_t bits;
} DoubleBitsCase;

static doubleResult parse_double_token_n(const char *token, uint64_t len)
{
	FunJsonToken token_obj = { 0 };
	FunJsonState state;
	doubleResult r;
	r.value = 0.0;
	r.error = ERROR_RESULT_NO_ERROR;

	ErrorResult err = fun_json_init(&state, (char *)token, len);
	if (fun_error_is_error(err)) {
		r.error = err;
		return r;
	}
	err = fun_json_next(&state, &token_obj);
	if (fun_error_is_error(err)) {
		r.error = err;
		return r;
	}
	if (token_obj.type != FUN_JSON_NUMBER) {
		r.error = ERROR_RESULT_JSON_TYPE_MISMATCH;
		return r;
	}
	return fun_json_token_as_double(&token_obj);
}

static bool double_bits_are(double value, uint64_t expected_bits)
{
	uint64_t bits = 0;
	voidResult copied = fun_memory_copy(&value, &bits, sizeof(bits));
	return fun_error_is_ok(copied.error) && bits == expected_bits;
}

static bool token_and_query_double(const char *token, uint64_t len,
								   double *direct_out, double *query_out)
{
	doubleResult direct = parse_double_token_n(token, len);
	if (fun_error_is_error(direct.error))
		return false;

	size_t doc_len = (size_t)len + 6;
	MemoryResult allocated = fun_memory_allocate(doc_len);
	if (fun_error_is_error(allocated.error))
		return false;
	char *doc = (char *)allocated.value;

	static const char prefix[] = "{\"x\":";
	voidResult copied_prefix = fun_memory_copy((Memory)prefix, (Memory)doc, 5);
	bool ok = fun_error_is_ok(copied_prefix.error);
	if (ok) {
		voidResult copied_token =
			fun_memory_copy((Memory)token, (Memory)(doc + 5), (size_t)len);
		ok = fun_error_is_ok(copied_token.error);
	}
	if (ok) {
		doc[5 + len] = '}';
		doubleResult queried =
			fun_json_query_double(doc, (uint64_t)doc_len, "x");
		ok = fun_error_is_ok(queried.error);
		if (ok)
			*query_out = queried.value;
	}
	Memory memory = doc;
	voidResult freed = fun_memory_free(&memory);
	if (fun_error_is_error(freed.error))
		ok = false;
	if (ok)
		*direct_out = direct.value;
	return ok;
}

static bool token_double_literal_is(const char *token, uint64_t len,
									double expected)
{
	double direct = 0.0;
	double queried = 0.0;
	return token_and_query_double(token, len, &direct, &queried) &&
		   direct == expected && queried == expected;
}

static bool token_double_bits_are(const char *token, uint64_t len,
								  uint64_t expected_bits)
{
	double direct = 0.0;
	double queried = 0.0;
	return token_and_query_double(token, len, &direct, &queried) &&
		   double_bits_are(direct, expected_bits) &&
		   double_bits_are(queried, expected_bits);
}

static bool check_double_literal_cases(const DoubleLiteralCase *cases,
									   uint64_t count)
{
	bool ok = true;
	for (uint64_t i = 0; i < count; i++) {
		if (!token_double_literal_is(cases[i].token,
									 fun_string_length(cases[i].token),
									 cases[i].expected))
			ok = false;
	}
	return ok;
}

static bool check_double_bits_cases(const DoubleBitsCase *cases, uint64_t count)
{
	bool ok = true;
	for (uint64_t i = 0; i < count; i++) {
		if (!token_double_bits_are(cases[i].token,
								   fun_string_length(cases[i].token),
								   cases[i].bits))
			ok = false;
	}
	return ok;
}

static void test_double_large_positive_exponent(void)
{
	static const DoubleBitsCase cases[] = {
		{ "1e309", DOUBLE_BITS_POS_INF },
		{ "-1e309", DOUBLE_BITS_NEG_INF },
		{ "1e200000000", DOUBLE_BITS_POS_INF },
		{ "1e9999999999999999999999999999999999999", DOUBLE_BITS_POS_INF },
	};
	int ok = check_double_bits_cases(cases, sizeof(cases) / sizeof(cases[0]));
	print_test_result("double extraction large positive exponents", ok);
}

static void test_double_large_negative_exponent(void)
{
	static const DoubleBitsCase cases[] = {
		{ "1e-324", DOUBLE_BITS_POS_ZERO },
		{ "1e-200000000", DOUBLE_BITS_POS_ZERO },
		{ "1e-9999999999999999999999999999999999999", DOUBLE_BITS_POS_ZERO },
		{ "-1e-9999999999999999999999999999999999999", DOUBLE_BITS_NEG_ZERO },
		{ "1e-400", DOUBLE_BITS_POS_ZERO },
	};
	int ok = check_double_bits_cases(cases, sizeof(cases) / sizeof(cases[0]));
	print_test_result("double extraction large negative exponents", ok);
}

static void test_double_zero_mantissa(void)
{
	static const DoubleBitsCase cases[] = {
		{ "0e999999999999999999", DOUBLE_BITS_POS_ZERO },
		{ "-0e999999999999999999", DOUBLE_BITS_NEG_ZERO },
		{ "0e-999999999999999999", DOUBLE_BITS_POS_ZERO },
		{ "0e309", DOUBLE_BITS_POS_ZERO },
		{ "-0", DOUBLE_BITS_NEG_ZERO },
	};
	int ok = check_double_bits_cases(cases, sizeof(cases) / sizeof(cases[0]));
	print_test_result("double extraction zero mantissa keeps sign", ok);
}

static void test_double_boundary_and_subnormal(void)
{
	static const DoubleLiteralCase cases[] = {
		{ "1e308", 0x1.1ccf385ebc8a0p+1023 },
		{ "1.7976931348623157e308", 0x1.fffffffffffffp+1023 },
		{ "2.2250738585072014e-308", 0x1p-1022 },
		{ "1e-308", 0x0.730d67819e8d2p-1022 },
		{ "1e-309", 0x0.0b8157268fdafp-1022 },
		{ "1e-323", 0x0.0000000000002p-1022 },
		{ "5e-324", 0x0.0000000000001p-1022 },
	};
	int ok =
		check_double_literal_cases(cases, sizeof(cases) / sizeof(cases[0]));
	print_test_result("double extraction boundary and subnormals", ok);
}

static void test_double_fractional_precision(void)
{
	static const DoubleLiteralCase cases[] = {
		{ "3.14", 0x1.91eb851eb851fp+1 },
		{ "0.1", 0x1.999999999999ap-4 },
		{ "0.01", 0x1.47ae147ae147bp-7 },
		{ "12.34", 0x1.8ae147ae147aep+3 },
		{ "1e123", 0x1.83425a5f872f1p+408 },
		{ "1e+123", 0x1.83425a5f872f1p+408 },
		{ "1e-123", 0x1.5275ed8d8f36cp-409 },
		{ "2E-99", 0x1.17f7d4ed8c33ep-328 },
		{ "-2.5e107", -0x1.b403dcc834e12p+356 },
		{ "0.1e309", 0x1.1ccf385ebc8a0p+1023 },
		{ "10e307", 0x1.1ccf385ebc8a0p+1023 },
		{ "1e-307", 0x1.1fa182c40c60ep-1020 },
		{ "99999999999999999", 0x1.6345785d8a001p+56 },
		{ "1234567890123456789012345", 0x1.056e0f36a6444p+80 },
		{ "0.0000000000000000000000000000000000000000000000001e50", 0x1.4p+3 },
	};
	static const DoubleBitsCase bit_cases[] = {
		{ "10e308", DOUBLE_BITS_POS_INF },
		{ "0.1234567890123456789", 0x3fbf9add3746f65fULL },
		{ "1.234567890123456789", 0x3ff3c0ca428c59fbULL },
		{ "12345678901234567.89", 0x4345ee2a2eb5a5c4ULL },
	};
	int ok =
		check_double_literal_cases(cases, sizeof(cases) / sizeof(cases[0]));
	ok = ok && check_double_bits_cases(bit_cases, sizeof(bit_cases) /
													  sizeof(bit_cases[0]));
	print_test_result("double extraction fractional scaling and precision", ok);
}

static void test_double_long_scale_cancellation(void)
{
	uint64_t zeros_a = 1000001;
	uint64_t len_a = 2 + zeros_a + 9;
	uint64_t zeros_b = 1000002;
	uint64_t len_b = 1 + zeros_b + 9;

	MemoryResult alloc_a = fun_memory_allocate((size_t)len_a);
	MemoryResult alloc_b = fun_memory_allocate((size_t)len_b);
	int ok = fun_error_is_ok(alloc_a.error) && fun_error_is_ok(alloc_b.error);

	if (ok) {
		char *token_a = (char *)alloc_a.value;
		token_a[0] = '0';
		token_a[1] = '.';
		for (uint64_t i = 0; i < zeros_a; i++)
			token_a[2 + i] = '0';
		voidResult copied = fun_memory_copy(
			(Memory) "1e1000002", (Memory)(token_a + 2 + zeros_a), (size_t)9);
		ok = fun_error_is_ok(copied.error) &&
			 token_double_literal_is(token_a, len_a, 0x1p+0);
	}
	if (ok) {
		char *token_b = (char *)alloc_b.value;
		token_b[0] = '1';
		for (uint64_t i = 0; i < zeros_b; i++)
			token_b[1 + i] = '0';
		voidResult copied = fun_memory_copy(
			(Memory) "e-1000002", (Memory)(token_b + 1 + zeros_b), (size_t)9);
		ok = fun_error_is_ok(copied.error) &&
			 token_double_literal_is(token_b, len_b, 0x1p+0);
	}
	if (!fun_error_is_error(alloc_a.error)) {
		Memory memory = alloc_a.value;
		voidResult freed = fun_memory_free(&memory);
		if (fun_error_is_error(freed.error))
			ok = 0;
	}
	if (!fun_error_is_error(alloc_b.error)) {
		Memory memory = alloc_b.value;
		voidResult freed = fun_memory_free(&memory);
		if (fun_error_is_error(freed.error))
			ok = 0;
	}
	print_test_result("double long decimal scale cancellation", ok);
}

static void test_double_exponent_timing(void)
{
	const char *pos_token = "1e2000000000";
	const char *neg_token = "1e-2000000000";

	uint64_t start = fun_timing_now_ns();
	doubleResult pos =
		parse_double_token_n(pos_token, fun_string_length(pos_token));
	uint64_t pos_elapsed = fun_timing_now_ns() - start;

	start = fun_timing_now_ns();
	doubleResult neg =
		parse_double_token_n(neg_token, fun_string_length(neg_token));
	uint64_t neg_elapsed = fun_timing_now_ns() - start;

	const char *pos_doc = "{\"x\":1e2000000000}";
	start = fun_timing_now_ns();
	doubleResult pos_q =
		fun_json_query_double(pos_doc, fun_string_length(pos_doc), "x");
	uint64_t pos_q_elapsed = fun_timing_now_ns() - start;

	const char *neg_doc = "{\"x\":1e-2000000000}";
	start = fun_timing_now_ns();
	doubleResult neg_q =
		fun_json_query_double(neg_doc, fun_string_length(neg_doc), "x");
	uint64_t neg_q_elapsed = fun_timing_now_ns() - start;

	int ok = fun_error_is_ok(pos.error) &&
			 double_bits_are(pos.value, DOUBLE_BITS_POS_INF) &&
			 fun_error_is_ok(neg.error) &&
			 double_bits_are(neg.value, DOUBLE_BITS_POS_ZERO) &&
			 fun_error_is_ok(pos_q.error) &&
			 double_bits_are(pos_q.value, DOUBLE_BITS_POS_INF) &&
			 fun_error_is_ok(neg_q.error) &&
			 double_bits_are(neg_q.value, DOUBLE_BITS_POS_ZERO) &&
			 pos_elapsed < 1000000000ULL && neg_elapsed < 1000000000ULL &&
			 pos_q_elapsed < 1000000000ULL && neg_q_elapsed < 1000000000ULL;
	print_test_result("double exponent conversion timing both branches", ok);
}

static void test_double_query_and_array(void)
{
	const char *inf_doc = "{\"x\":1e200000000}";
	doubleResult r1 =
		fun_json_query_double(inf_doc, fun_string_length(inf_doc), "x");
	const char *neg_zero_doc = "{\"x\":-1e-999999999999999999}";
	doubleResult r2 = fun_json_query_double(
		neg_zero_doc, fun_string_length(neg_zero_doc), "x");
	const char *zero_doc = "{\"x\":0e999999999999999999}";
	doubleResult r3 =
		fun_json_query_double(zero_doc, fun_string_length(zero_doc), "x");

	int ok = fun_error_is_ok(r1.error) &&
			 double_bits_are(r1.value, DOUBLE_BITS_POS_INF) &&
			 fun_error_is_ok(r2.error) &&
			 double_bits_are(r2.value, DOUBLE_BITS_NEG_ZERO) &&
			 fun_error_is_ok(r3.error) &&
			 double_bits_are(r3.value, DOUBLE_BITS_POS_ZERO);

	const char *array_doc = "{\"a\":[1e400,-1e400,1e-400]}";
	double out[3];
	uint64_tResult arr = fun_json_query_double_array(
		array_doc, fun_string_length(array_doc), "a", out, 3);
	ok = ok && fun_error_is_ok(arr.error) && arr.value == 3 &&
		 double_bits_are(out[0], DOUBLE_BITS_POS_INF) &&
		 double_bits_are(out[1], DOUBLE_BITS_NEG_INF) &&
		 double_bits_are(out[2], DOUBLE_BITS_POS_ZERO);
	print_test_result("double query and array share bounded conversion", ok);
}

static void test_double_validation_errors(void)
{
	doubleResult null_result = fun_json_token_as_double(NULL);
	int ok = fun_error_is_error(null_result.error) &&
			 null_result.error.code == ERROR_CODE_NULL_POINTER;

	const char *string_doc = "\"text\"";
	FunJsonState state;
	FunJsonToken token = { 0 };
	ErrorResult err = fun_json_init(&state, (char *)string_doc,
									fun_string_length(string_doc));
	if (fun_error_is_ok(err))
		err = fun_json_next(&state, &token);
	ok = ok && fun_error_is_ok(err) && token.type == FUN_JSON_STRING;
	if (ok) {
		doubleResult sr = fun_json_token_as_double(&token);
		ok = fun_error_is_error(sr.error) &&
			 sr.error.code == ERROR_CODE_JSON_TYPE_MISMATCH;
	}

	doubleResult high = parse_double_token_n("1e309", 5);
	doubleResult low = parse_double_token_n("1e-400", 6);
	ok = ok && fun_error_is_ok(high.error) &&
		 double_bits_are(high.value, DOUBLE_BITS_POS_INF) &&
		 fun_error_is_ok(low.error) &&
		 double_bits_are(low.value, DOUBLE_BITS_POS_ZERO);
	print_test_result("double extraction validation and error codes", ok);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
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
	test_double_large_positive_exponent();
	test_double_large_negative_exponent();
	test_double_zero_mantissa();
	test_double_boundary_and_subnormal();
	test_double_fractional_precision();
	test_double_long_scale_cancellation();
	test_double_exponent_timing();
	test_double_query_and_array();
	test_double_validation_errors();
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
	test_strict_string_allowed_and_invalid_escapes();
	test_strict_string_unicode_escapes();
	test_strict_string_control_and_utf8();
	test_strict_string_keys();
	test_unterminated_invalid_byte_wins();
	test_stream_string_escaped_equivalence();
	test_stream_string_split_positions();
	test_stream_string_unterminated_and_invalid();
	test_decoded_copy_escapes();
	test_decoded_copy_utf8_and_key();
	test_decoded_copy_buffer_fit_and_nul();
	test_query_string_decodes();
	test_query_string_array_decodes_and_fits();
	test_validate_valid_documents();
	test_validate_and_iterate_nested_after_comma();
	test_validate_nulls_empty_and_bounds();
	test_validate_trailing_and_unclosed();
	test_validate_structural_errors();
	test_validate_literals_numbers_strings();
	test_validate_nesting_limit();
	test_validate_non_mutation();
	test_next_strict_structural_oneshot_chunked();
	test_next_key_without_colon_eof();
	test_next_trailing_comma_chunked_determinism();
	test_stream_root_scalar_window_end();
	test_stream_number_literal_boundaries();
	test_query_validates_whole_document();
	test_query_decoded_keys();
	test_token_value_equals_decoded();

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
