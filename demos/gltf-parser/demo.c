// glTF Parser Demo — Streaming via Fundamental Library
// Reads Sponza.gltf (175,749 bytes) in 4 KiB chunks through a bounded 64 KiB
// parse window, compacting the window after each chunk's tokens.

#include "fundamental/console/console.h"
#include "fundamental/string/string.h"
#include "fundamental/memory/memory.h"
#include "fundamental/stream/stream.h"
#include "fundamental/async/async.h"
#include "fundamental/json/json.h"

#define READ_SIZE 4096
#define PARSE_CAPACITY 65536

static void print_count(const char *label, int64_t count)
{
	char buf[64];
	StringTemplateParam params[] = {
		{ .key = "label", .value = { .stringValue = label } },
		{ .key = "count", .value = { .intValue = count } },
	};
	fun_string_template("  ${label}: #{count}", params, 2, buf, sizeof(buf));
	fun_console_write_line(buf);
}

// Grows the parse window when the retained bytes plus the read that is about to
// land no longer fit. The condition is a range, not `retained == capacity`.
static bool grow_parse_window(Memory *parse_memory, FunJsonState *state,
							  uint64_t *capacity, uint64_t needed)
{
	if (needed <= *capacity)
		return true;

	uint64_t wanted = *capacity;
	while (wanted < needed)
		wanted *= 2;

	MemoryResult grown = fun_memory_reallocate(*parse_memory, (size_t)wanted);
	if (fun_error_is_error(grown.error))
		return false;

	*parse_memory = grown.value;
	*capacity = wanted;
	state->_data = (char *)grown.value;
	return true;
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;

	// --- Read buffer for the stream, separate parse window for the parser ---
	MemoryResult read_memory = fun_memory_allocate(READ_SIZE);
	if (fun_error_is_error(read_memory.error)) {
		fun_console_write_line("ERR: memory allocation failed");
		return 1;
	}

	MemoryResult parse_memory = fun_memory_allocate(PARSE_CAPACITY);
	if (fun_error_is_error(parse_memory.error)) {
		fun_console_write_line("ERR: memory allocation failed");
		(void)fun_memory_free(&read_memory.value);
		return 1;
	}
	char *parse = (char *)parse_memory.value;
	uint64_t capacity = PARSE_CAPACITY;

	// --- Open the file and wrap it in a stream over the handle ---
	FileHandle handle = { 0 };
	if (fun_error_is_error(
			fun_async_await_result(fun_file_open(&handle, "Sponza.gltf",
												 FUN_FILE_READ, FILE_MODE_AUTO),
								   -1))) {
		fun_console_write_line("ERR: failed to open file");
		(void)fun_memory_free(&read_memory.value);
		(void)fun_memory_free(&parse_memory.value);
		return 1;
	}
	FunFileStreamState stream_state = { 0 };
	FunStream stream = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_stream_from_file(&stream_state, &handle, &stream), -1))) {
		fun_console_write_line("ERR: failed to open file");
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		(void)fun_memory_free(&read_memory.value);
		(void)fun_memory_free(&parse_memory.value);
		return 1;
	}

	// --- Init JSON parser on an empty window ---
	FunJsonState state;
	fun_json_init(&state, parse, 0);

	fun_console_write_line("=== Streaming glTF Parser ===");
	fun_console_write_line("");

	int64_t obj_starts = 0, obj_ends = 0, keys = 0, strings = 0, numbers = 0;
	int64_t scalar_count = 0, vec2_count = 0, vec3_count = 0, vec4_count = 0;
	int64_t chunks = 0;
	bool type_key_active = false;
	uint64_t retained = 0;
	int exit_code = 0;
	// Caller-side truncation detection: only the caller knows that its input
	// is exhausted, so a window that still ends inside a token at EOF is a
	// truncated document, not a finished one.
	FunJsonTokenType last_stop = FUN_JSON_INCOMPLETE;

	// --- Read + parse loop ---
	while (1) {
		size_t bytes_read = 0;
		if (fun_error_is_error(fun_async_await_result(
				fun_stream_read(&stream, read_memory.value, READ_SIZE,
								&bytes_read),
				-1))) {
			fun_console_write_line("ERR: stream read failed");
			exit_code = 1;
			break;
		}
		if (bytes_read == 0)
			break;
		chunks++;

		if (!grow_parse_window(&parse_memory.value, &state, &capacity,
							   retained + bytes_read)) {
			fun_console_write_line("ERR: parse window growth failed");
			exit_code = 1;
			break;
		}
		parse = (char *)parse_memory.value;

		voidResult copied =
			fun_memory_copy(read_memory.value, parse + retained, bytes_read);
		if (fun_error_is_error(copied.error)) {
			fun_console_write_line("ERR: buffer copy failed");
			exit_code = 1;
			break;
		}
		retained += bytes_read;

		// The caller owns the window length: retained bytes plus this read.
		ErrorResult fed = fun_json_feed(&state, retained);
		if (fun_error_is_error(fed)) {
			fun_console_write_line(fed.message);
			exit_code = 1;
			break;
		}

		FunJsonToken t;
		while (1) {
			ErrorResult err = fun_json_next(&state, &t);
			if (fun_error_is_error(err)) {
				fun_console_write_line(err.message);
				exit_code = 1;
				break;
			}
			if (t.type == FUN_JSON_INCOMPLETE || t.type == FUN_JSON_TOKEN_END) {
				last_stop = t.type;
				break;
			}

			switch (t.type) {
			case FUN_JSON_OBJECT_START:
				obj_starts++;
				break;
			case FUN_JSON_OBJECT_END:
				obj_ends++;
				break;
			case FUN_JSON_KEY:
				keys++;
				if (t.length == 4 && t.value[0] == 't' && t.value[1] == 'y' &&
					t.value[2] == 'p' && t.value[3] == 'e')
					type_key_active = true;
				else
					type_key_active = false;
				break;
			case FUN_JSON_STRING:
				strings++;
				if (type_key_active) {
					if (fun_json_token_value_equals(&t, "SCALAR"))
						scalar_count++;
					else if (fun_json_token_value_equals(&t, "VEC2"))
						vec2_count++;
					else if (fun_json_token_value_equals(&t, "VEC3"))
						vec3_count++;
					else if (fun_json_token_value_equals(&t, "VEC4"))
						vec4_count++;
				}
				type_key_active = false;
				break;
			case FUN_JSON_NUMBER:
				numbers++;
				break;
			default:
				break;
			}
		}
		if (exit_code != 0)
			break;

		// Token values point into the window, so they are consumed above
		// before the window shifts.
		uint64_tResult compacted = fun_json_compact(&state);
		if (fun_error_is_error(compacted.error)) {
			fun_console_write_line(compacted.error.message);
			exit_code = 1;
			break;
		}
		retained = compacted.value;
	}

	// --- Cleanup ---
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	(void)fun_memory_free(&read_memory.value);
	(void)fun_memory_free(&parse_memory.value);

	if (exit_code != 0)
		return exit_code;

	// The last drain must have reached the end of the document and unwound every
	// container: a pending token at EOF means the file stopped mid-value (a bare
	// scalar root such as `42` is legitimately incomplete without a delimiter),
	// and a non-zero depth means the root object/array was never closed. The
	// parser cannot report either on its own, because a drained window and a
	// finished document both yield FUN_JSON_TOKEN_END.
	if (last_stop != FUN_JSON_TOKEN_END || state._depth != 0) {
		fun_console_write_line("ERR: incomplete JSON document");
		return 1;
	}

	fun_console_write_line("Token counts:");
	print_count("objects (starts)", obj_starts);
	print_count("objects (ends)", obj_ends);
	print_count("keys", keys);
	print_count("strings", strings);
	print_count("numbers", numbers);
	print_count("chunks read", chunks);
	fun_console_write_line("");

	fun_console_write_line("Accessor types (from streaming):");
	print_count("SCALAR", scalar_count);
	print_count("VEC2", vec2_count);
	print_count("VEC3", vec3_count);
	print_count("VEC4", vec4_count);
	fun_console_write_line("");

	fun_console_write_line("Done.");
	return 0;
}
