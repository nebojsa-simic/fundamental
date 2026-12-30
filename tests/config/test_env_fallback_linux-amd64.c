/*
 * Environment fallback regression test - Linux AMD64.
 *
 * Issue #9: the Linux env fallback in arch/config/linux-amd64/env.c read
 * /proc/self/environ into a single 64 KiB array while requesting 64 KiB, so
 * a 64 KiB-or-larger environment block made the read write its terminator one
 * byte past the array.
 *
 * The fallback now streams /proc/self/environ through a fixed-size chunk
 * buffer with raw syscalls only, so variables past 64 KiB and values crossing
 * that point resolve in full. The block is only large enough to exercise the
 * real fallback when execve() supplies it, so this unit re-executes the test
 * binary with custom environment blocks and checks the fallback through
 * fun_arch_set_envp(NULL):
 *
 *   --child-big    entries positioned past/across 64 KiB
 *   --child-cut    a 200-byte value crossing 64 KiB
 *   --child-small  a small block with a 2000-byte value
 *
 * Children print advisory per-check lines and _exit() with their failure
 * count; the parent counts one result per child. The stream-parser callback
 * tests and invalid-argument checks run directly in the parent.
 */

#include <stddef.h>
#include <stdint.h>
#include <sys/wait.h>
#include <unistd.h>

#include "fundamental/console/console.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "../../src/config/configEnvStream.h"
#include "../../src/config/configPlatformEnv.h"

#include "platform_tests.h"

/* Internal to the config module; no public header exposes them. */
extern void fun_arch_set_envp(const char **envp);

/* Test-local layout constant: places straddling entries across the
 * historical 64 KiB fallback point in the child environment block. */
#define LAYOUT_64K_BOUNDARY 65536u

#define BLOCK_CAPACITY (256u * 1024u)
#define ENVP_CAPACITY 16

#define FIRST_ENTRY "FUN_ENV_FALLBACK_FIRST=first-ok"
#define FIRST_NAME "FUN_ENV_FALLBACK_FIRST"
#define FIRST_VALUE "first-ok"

#define PAD1_PREFIX "FUN_ENV_FALLBACK_PAD1="
#define PAD2_PREFIX "FUN_ENV_FALLBACK_PAD2="
#define PAD3_PREFIX "FUN_ENV_FALLBACK_PAD3="

#define INSIDE_ENTRY "FUN_ENV_FALLBACK_INSIDE=inside-ok"
#define INSIDE_NAME "FUN_ENV_FALLBACK_INSIDE"
#define INSIDE_VALUE "inside-ok"

#define TAIL_ENTRY "FUN_ENV_FALLBACK_TAIL=tail-ok"
#define TAIL_NAME "FUN_ENV_FALLBACK_TAIL"
#define TAIL_VALUE "tail-ok"

#define CUT_NAME "FUN_ENV_FALLBACK_CUT"
#define CUT_ENTRY_PREFIX CUT_NAME "="
#define CUT_VALUE_CHARS 200u
#define CUT_TAIL_ENTRY "FUN_ENV_FALLBACK_CUT_TAIL=cut-tail-ok"
#define CUT_TAIL_NAME "FUN_ENV_FALLBACK_CUT_TAIL"
#define CUT_TAIL_VALUE "cut-tail-ok"

#define LONG_NAME "FUN_ENV_FALLBACK_LONG"
#define LONG_VALUE_CHARS 2000u

#define ASAN_OPTIONS_ENTRY "ASAN_OPTIONS=detect_leaks=0"
#define ABSENT_NAME "FUN_ENV_FALLBACK_ABSENT"

/* 25-byte prefix plus 'a' padding, 195 bytes total. */
#define STRADDLE_PREFIX "FUN_ENV_FALLBACK_STRADDLE_"
#define STRADDLE_NAME_CHARS 195u
#define STRADDLE_VALUE "straddle-ok"

static const unsigned char kZeroFill[LONG_VALUE_CHARS + 1] = { 0 };
static const unsigned char kGuardFill[16] = { 0xA5, 0xA5, 0xA5, 0xA5,
											  0xA5, 0xA5, 0xA5, 0xA5,
											  0xA5, 0xA5, 0xA5, 0xA5,
											  0xA5, 0xA5, 0xA5, 0xA5 };

struct BlockLayout {
	/* Offset of the straddling entry (straddle block) or the CUT entry
	 * (cut block). */
	size_t entry_offset;
	/* Offset of INSIDE's terminator; only set by the straddle builder. */
	size_t inside_nul_offset;
	size_t total;
};

static char g_block[BLOCK_CAPACITY];

static int g_child_failed = 0;

/* ------------------------------------------------------------------
 * Output helpers
 * ------------------------------------------------------------------ */

static void child_check(const char *name, int ok)
{
	if (ok) {
		fun_console_write(PLATFORM_TEST_GREEN_CHECK);
		fun_console_write("   ");
		fun_console_write_line(name);
	} else {
		fun_console_write(PLATFORM_TEST_RED_CROSS);
		fun_console_write("   ");
		fun_console_write_line(name);
		g_child_failed++;
	}
}

static void child_status(const char *mode, int status)
{
	char num[32];

	fun_console_write("      ");
	fun_console_write(mode);
	if (WIFSIGNALED(status)) {
		fun_console_write(": killed by signal ");
		fun_string_from_int((int64_t)WTERMSIG(status), 10, num, sizeof(num));
		fun_console_write_line(num);
	} else if (WIFEXITED(status)) {
		fun_console_write(": exited ");
		fun_string_from_int((int64_t)WEXITSTATUS(status), 10, num, sizeof(num));
		fun_console_write_line(num);
	} else {
		fun_console_write_line(": did not exit normally");
	}
}

/* ------------------------------------------------------------------
 * Block construction
 * ------------------------------------------------------------------ */

static void write_entry(char *block, size_t *offset, size_t capacity,
						const char *text)
{
	size_t len = (size_t)fun_string_length(text);
	size_t i;

	if (*offset + 1 >= capacity)
		return;
	for (i = 0; i < len && *offset + 1 < capacity; i++)
		block[*offset + i] = text[i];
	block[*offset + i] = '\0';
	*offset += i + 1;
}

static void write_filler(char *block, size_t *offset, size_t capacity,
						 const char *entry_prefix, size_t extra_chars,
						 char fill)
{
	size_t i;

	write_entry(block, offset, capacity, entry_prefix);
	/* Replace the terminator just written with fill bytes, then re-add it. */
	(*offset)--;
	for (i = 0; i < extra_chars && *offset + 1 < capacity; i++)
		block[(*offset)++] = fill;
	block[(*offset)++] = '\0';
}

static void build_straddle_name(char *out, size_t out_size)
{
	size_t prefix_chars = sizeof(STRADDLE_PREFIX) - 1;
	size_t i;

	for (i = 0; i < prefix_chars && i + 1 < out_size; i++)
		out[i] = STRADDLE_PREFIX[i];
	while (i + 1 < out_size && i < STRADDLE_NAME_CHARS)
		out[i++] = 'a';
	out[i] = '\0';
}

static void build_cut_entry(char *out, size_t out_size)
{
	size_t prefix_chars = sizeof(CUT_ENTRY_PREFIX) - 1;
	size_t i;

	if (prefix_chars + CUT_VALUE_CHARS + 1 > out_size)
		return;
	for (i = 0; i < prefix_chars; i++)
		out[i] = CUT_ENTRY_PREFIX[i];
	for (i = 0; i < CUT_VALUE_CHARS; i++)
		out[prefix_chars + i] = 'c';
	out[prefix_chars + CUT_VALUE_CHARS] = '\0';
}

/*
 * Block 1: FIRST, a filler, INSIDE ending 11 bytes before the boundary, the
 * straddling entry starting 10 bytes before the boundary, a large filler,
 * TAIL.
 */
static int build_straddle_block(char **envp, struct BlockLayout *layout)
{
	char straddle_entry[STRADDLE_NAME_CHARS + 32];
	size_t offset = 0;
	size_t pad_len;
	size_t position = 0;
	size_t boundary = LAYOUT_64K_BOUNDARY;
	size_t inside_start =
		boundary - 11 - (size_t)fun_string_length(INSIDE_ENTRY);

	if (inside_start <= (size_t)fun_string_length(FIRST_ENTRY) + 1)
		return -1;

	envp[position++] = g_block;
	write_entry(g_block, &offset, BLOCK_CAPACITY, FIRST_ENTRY);

	/* Filler between FIRST and INSIDE. */
	pad_len =
		inside_start - offset - (size_t)fun_string_length(PAD1_PREFIX) - 1;
	envp[position++] = g_block + offset;
	write_filler(g_block, &offset, BLOCK_CAPACITY, PAD1_PREFIX, pad_len, 'p');
	if (offset != inside_start)
		return -1;

	envp[position++] = g_block + offset;
	layout->inside_nul_offset =
		offset + (size_t)fun_string_length(INSIDE_ENTRY);
	write_entry(g_block, &offset, BLOCK_CAPACITY, INSIDE_ENTRY);
	if (offset != boundary - 10)
		return -1;

	build_straddle_name(straddle_entry, sizeof(straddle_entry));
	char straddle_full[STRADDLE_NAME_CHARS + 32];
	fun_string_join(straddle_entry, "=" STRADDLE_VALUE, straddle_full,
					sizeof(straddle_full));
	envp[position++] = g_block + offset;
	layout->entry_offset = offset;
	write_entry(g_block, &offset, BLOCK_CAPACITY, straddle_full);

	envp[position++] = g_block + offset;
	write_filler(g_block, &offset, BLOCK_CAPACITY, PAD2_PREFIX, 70000u, 'q');

	envp[position++] = g_block + offset;
	write_entry(g_block, &offset, BLOCK_CAPACITY, TAIL_ENTRY);

	envp[position++] = g_block + offset;
	write_entry(g_block, &offset, BLOCK_CAPACITY, ASAN_OPTIONS_ENTRY);

	envp[position] = NULL;
	layout->total = offset;
	return position < ENVP_CAPACITY ? 0 : -1;
}

/*
 * Block 2: FIRST, a filler so the CUT entry starts 50 bytes before the
 * boundary, a 200-byte CUT value crossing the boundary, a named tail entry.
 */
static int build_cut_block(char **envp, struct BlockLayout *layout)
{
	char cut_entry[sizeof(CUT_ENTRY_PREFIX) + CUT_VALUE_CHARS + 1];
	size_t offset = 0;
	size_t pad_len;
	size_t position = 0;
	size_t boundary = LAYOUT_64K_BOUNDARY;
	size_t cut_start = boundary - 50;

	envp[position++] = g_block;
	write_entry(g_block, &offset, BLOCK_CAPACITY, FIRST_ENTRY);

	pad_len = cut_start - offset - (size_t)fun_string_length(PAD3_PREFIX) - 1;
	envp[position++] = g_block + offset;
	write_filler(g_block, &offset, BLOCK_CAPACITY, PAD3_PREFIX, pad_len, 'r');
	if (offset != cut_start)
		return -1;

	build_cut_entry(cut_entry, sizeof(cut_entry));
	envp[position++] = g_block + offset;
	layout->entry_offset = offset;
	write_entry(g_block, &offset, BLOCK_CAPACITY, cut_entry);

	envp[position++] = g_block + offset;
	write_entry(g_block, &offset, BLOCK_CAPACITY, CUT_TAIL_ENTRY);

	envp[position++] = g_block + offset;
	write_entry(g_block, &offset, BLOCK_CAPACITY, ASAN_OPTIONS_ENTRY);

	envp[position] = NULL;
	layout->total = offset;
	return position < ENVP_CAPACITY ? 0 : -1;
}

/* ------------------------------------------------------------------
 * Child checks
 * ------------------------------------------------------------------ */

static int lookup_equals(const char *name, const char *expected)
{
	char out[256];
	size_t out_len = 0;

	fun_memory_copy((Memory)kZeroFill, (Memory)out, sizeof(out));
	if (fun_platform_env_lookup(name, out, sizeof(out), &out_len) !=
		FUN_PLATFORM_ENV_FOUND)
		return 0;
	return out_len == (size_t)fun_string_length(expected) &&
		   fun_string_compare(out, expected) == 0;
}

static int lookup_not_found(const char *name)
{
	char out[256];
	size_t out_len = 123;

	fun_memory_copy((Memory)kZeroFill, (Memory)out, sizeof(out));
	return fun_platform_env_lookup(name, out, sizeof(out), &out_len) ==
			   FUN_PLATFORM_ENV_NOT_FOUND &&
		   out_len == 0;
}

static void child_big(void)
{
	char straddle_name[STRADDLE_NAME_CHARS + 1];

	build_straddle_name(straddle_name, sizeof(straddle_name));
	fun_arch_set_envp(NULL);

	child_check("env_fallback_first_variable_found",
				lookup_equals(FIRST_NAME, FIRST_VALUE));
	child_check("env_fallback_inside_capacity_found",
				lookup_equals(INSIDE_NAME, INSIDE_VALUE));
	child_check("env_fallback_tail_beyond_capacity_found",
				lookup_equals(TAIL_NAME, TAIL_VALUE));
	child_check("env_fallback_straddling_name_found",
				lookup_equals(straddle_name, STRADDLE_VALUE));
	child_check("env_fallback_absent_name_not_found",
				lookup_not_found(ABSENT_NAME));
}

static void child_cut(void)
{
	char out[512];
	size_t out_len = 0;
	size_t i;
	int full_ok;
	int canary_ok;

	fun_arch_set_envp(NULL);

	fun_memory_copy((Memory)kZeroFill, (Memory)out, sizeof(out));
	full_ok = fun_platform_env_lookup(CUT_NAME, out, sizeof(out), &out_len) ==
				  FUN_PLATFORM_ENV_FOUND &&
			  out_len == CUT_VALUE_CHARS;
	for (i = 0; full_ok && i < CUT_VALUE_CHARS; i++)
		full_ok = out[i] == 'c';
	child_check("env_fallback_straddling_value_full", full_ok);

	/* Too-small call into a 16-byte buffer with canary guard bytes. */
	struct {
		char buffer[16];
		unsigned char guard[16];
	} canary;
	fun_memory_copy((Memory)kGuardFill, (Memory)canary.buffer,
					sizeof(canary.buffer));
	fun_memory_copy((Memory)kGuardFill, (Memory)canary.guard,
					sizeof(canary.guard));
	out_len = 999;
	canary_ok = fun_platform_env_lookup(CUT_NAME, canary.buffer,
										sizeof(canary.buffer), &out_len) ==
					FUN_PLATFORM_ENV_TOO_SMALL &&
				out_len == CUT_VALUE_CHARS + 1;
	/* The parser writes at most buf_size - 1 bytes while counting. */
	canary_ok = canary_ok &&
				fun_memory_compare((Memory)canary.guard, (Memory)kGuardFill,
								   sizeof(canary.guard))
						.value == 0 &&
				(unsigned char)canary.buffer[15] == 0xA5;
	child_check("env_fallback_straddling_value_too_small_canary", canary_ok);

	child_check("env_fallback_cut_tail_beyond_capacity_found",
				lookup_equals(CUT_TAIL_NAME, CUT_TAIL_VALUE));
}

static void child_small(void)
{
	char out[LONG_VALUE_CHARS + 1];
	size_t out_len = 0;
	int long_ok;

	fun_arch_set_envp(NULL);

	child_check("env_fallback_small_block_value_found",
				lookup_equals(FIRST_NAME, FIRST_VALUE));
	child_check("env_fallback_small_block_absent_name_not_found",
				lookup_not_found(ABSENT_NAME));

	fun_memory_copy((Memory)kZeroFill, (Memory)out, sizeof(out));
	long_ok = fun_platform_env_lookup(LONG_NAME, out, sizeof(out), &out_len) ==
				  FUN_PLATFORM_ENV_FOUND &&
			  out_len == LONG_VALUE_CHARS && out[LONG_VALUE_CHARS] == '\0' &&
			  out[0] == 'z' && out[LONG_VALUE_CHARS - 1] == 'z';
	child_check("env_fallback_small_block_long_value_2000", long_ok);
}

static void finish_child(void)
{
	fun_console_flush();
	_exit(g_child_failed ? 1 : 0);
}

/* ------------------------------------------------------------------
 * Stream-parser callback tests (parent)
 * ------------------------------------------------------------------ */

typedef struct {
	const char *data;
	size_t len;
	size_t pos;
	size_t chunk;
	int fail_after;
	size_t fail_at;
} FakeReader;

static long fake_reader(void *context, char *buffer, size_t size)
{
	FakeReader *reader = (FakeReader *)context;
	if (reader->fail_after && reader->pos >= reader->fail_at)
		return -1;
	if (reader->pos >= reader->len)
		return 0;
	size_t n = reader->len - reader->pos;
	if (n > size)
		n = size;
	if (reader->chunk > 0 && n > reader->chunk)
		n = reader->chunk;
	if (reader->fail_after && reader->pos < reader->fail_at &&
		reader->pos + n > reader->fail_at)
		n = reader->fail_at - reader->pos;
	for (size_t i = 0; i < n; i++)
		buffer[i] = reader->data[reader->pos + i];
	reader->pos += n;
	return (long)n;
}

static size_t build_boundary_stream(char *buf, size_t cap, size_t split_pos,
									const char *target_entry)
{
	size_t filler_len = 4096 - split_pos;
	size_t pad_len = filler_len - 5; /* "PAD=" + pad + NUL */
	size_t pos = 0;

	if (filler_len < 5 || filler_len > cap)
		return 0;
	buf[pos++] = 'P';
	buf[pos++] = 'A';
	buf[pos++] = 'D';
	buf[pos++] = '=';
	for (size_t i = 0; i < pad_len; i++)
		buf[pos++] = 'x';
	buf[pos++] = '\0';
	size_t tlen = (size_t)fun_string_length(target_entry);
	if (pos + tlen + 1 > cap)
		return 0;
	fun_memory_copy((Memory)(target_entry), (Memory)(buf + pos), tlen);
	pos += tlen;
	buf[pos++] = '\0';
	return pos;
}

static int run_boundary_case(const char *name, const char *target_entry,
							 size_t split_pos, const char *expected)
{
	static char stream[4096 + 256];
	size_t len =
		build_boundary_stream(stream, sizeof(stream), split_pos, target_entry);
	if (len == 0)
		return 0;
	FakeReader reader = { stream, len, 0, 0, 0, 0 };
	char out[64];
	size_t out_len = 999;
	FunPlatformEnvStatus status = fun_config_env_stream_lookup(
		name, fake_reader, &reader, out, sizeof(out), &out_len);
	return status == FUN_PLATFORM_ENV_FOUND &&
		   out_len == (size_t)fun_string_length(expected) &&
		   fun_string_compare(out, expected) == 0;
}

static int test_env_stream_chunk_boundary_name(void)
{
	const char *entry = "BOUNDARY_NAME=name-ok";
	/* Split after 4 bytes of the 13-byte name. */
	return run_boundary_case("BOUNDARY_NAME", entry, 4, "name-ok");
}

static int test_env_stream_chunk_boundary_separator(void)
{
	const char *entry = "SEP=sep-ok";
	/* '=' is at index 3, first byte of chunk 2. */
	return run_boundary_case("SEP", entry, 3, "sep-ok");
}

static int test_env_stream_chunk_boundary_value(void)
{
	const char *entry = "VALUE_NAME=value-ok";
	/* Split after 'val' inside the value (index 14). */
	return run_boundary_case("VALUE_NAME", entry, 14, "value-ok");
}

static int test_env_stream_chunk_boundary_terminator(void)
{
	const char *entry = "TERM_NAME=term-ok";
	/* The terminating NUL is at (size_t)fun_string_length(entry), first byte of chunk 2. */
	return run_boundary_case("TERM_NAME", entry,
							 (size_t)fun_string_length(entry), "term-ok");
}

static int test_env_stream_partial_reads(void)
{
	const char *stream = "OTHER=no\0PARTIAL=one-byte-ok\0";
	FakeReader reader = { stream, sizeof("OTHER=no\0PARTIAL=one-byte-ok"),
						  0,	  1,
						  0,	  0 };
	char out[64];
	size_t out_len = 999;
	FunPlatformEnvStatus status = fun_config_env_stream_lookup(
		"PARTIAL", fake_reader, &reader, out, sizeof(out), &out_len);
	return status == FUN_PLATFORM_ENV_FOUND && out_len == 11 &&
		   fun_string_compare(out, "one-byte-ok") == 0;
}

static int test_env_stream_reader_error(void)
{
	FakeReader immediate = { "", 0, 0, 0, 1, 0 };
	char out[64];
	size_t out_len = 123;
	FunPlatformEnvStatus first = fun_config_env_stream_lookup(
		"PARTIAL", fake_reader, &immediate, out, sizeof(out), &out_len);
	int ok = first == FUN_PLATFORM_ENV_ERROR && out_len == 0;

	const char *partial = "PARTIAL=part";
	FakeReader late = { partial, (size_t)fun_string_length(partial), 0, 0,
						1,		 (size_t)fun_string_length(partial) };
	out_len = 123;
	FunPlatformEnvStatus second = fun_config_env_stream_lookup(
		"PARTIAL", fake_reader, &late, out, sizeof(out), &out_len);
	ok = ok && second == FUN_PLATFORM_ENV_ERROR && out_len == 0;
	return ok;
}

static int test_env_stream_eof_in_value(void)
{
	const char *stream = "FOO=bar";
	FakeReader reader = {
		stream, (size_t)fun_string_length(stream), 0, 0, 0, 0
	};
	char out[64];
	size_t out_len = 999;
	FunPlatformEnvStatus status = fun_config_env_stream_lookup(
		"FOO", fake_reader, &reader, out, sizeof(out), &out_len);
	return status == FUN_PLATFORM_ENV_FOUND && out_len == 3 &&
		   fun_string_compare(out, "bar") == 0;
}

static int test_env_stream_single_char_name(void)
{
	const char stream[] = "B=x\0A=single\0";
	FakeReader reader = { stream, sizeof(stream) - 1, 0, 0, 0, 0 };
	char out[64];
	size_t out_len = 999;
	FunPlatformEnvStatus status = fun_config_env_stream_lookup(
		"A", fake_reader, &reader, out, sizeof(out), &out_len);
	return status == FUN_PLATFORM_ENV_FOUND && out_len == 6 &&
		   fun_string_compare(out, "single") == 0;
}

static int test_env_stream_invalid_arguments(void)
{
	FakeReader reader = { "A=b", 4, 0, 0, 0, 0 };
	char out[16];
	size_t out_len = 123;
	int ok = fun_config_env_stream_lookup(NULL, fake_reader, &reader, out,
										  sizeof(out),
										  &out_len) == FUN_PLATFORM_ENV_ERROR &&
			 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_config_env_stream_lookup("", fake_reader, &reader, out,
									  sizeof(out),
									  &out_len) == FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_config_env_stream_lookup("A", NULL, &reader, out, sizeof(out),
									  &out_len) == FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_config_env_stream_lookup("A", fake_reader, &reader, NULL,
									  sizeof(out),
									  &out_len) == FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_config_env_stream_lookup("A", fake_reader, &reader, out, 0,
									  &out_len) == FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	ok = ok && fun_config_env_stream_lookup("A", fake_reader, &reader, out,
											sizeof(out),
											NULL) == FUN_PLATFORM_ENV_ERROR;
	return ok;
}

static int test_env_lookup_rejects_invalid_arguments(void)
{
	char out[16];
	size_t out_len = 123;
	fun_arch_set_envp(NULL);

	int ok = fun_platform_env_lookup(NULL, out, sizeof(out), &out_len) ==
				 FUN_PLATFORM_ENV_ERROR &&
			 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_platform_env_lookup("", out, sizeof(out), &out_len) ==
			 FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_platform_env_lookup("A", NULL, sizeof(out), &out_len) ==
			 FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_platform_env_lookup("A", out, 0, &out_len) ==
			 FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	ok = ok && fun_platform_env_lookup("A", out, sizeof(out), NULL) ==
				   FUN_PLATFORM_ENV_ERROR;
	return ok;
}

/* ------------------------------------------------------------------
 * Parent: spawn children and count one result per run
 * ------------------------------------------------------------------ */

static void resolve_self(const char *arg0, char *out, size_t out_size)
{
	long n;

	if (out_size < 2) {
		if (out_size > 0)
			out[0] = '\0';
		return;
	}

	n = readlink("/proc/self/exe", out, out_size - 1);
	if (n > 0) {
		out[n] = '\0';
		return;
	}

	if (arg0) {
		size_t i = 0;
		while (arg0[i] && i + 1 < out_size) {
			out[i] = arg0[i];
			i++;
		}
		out[i] = '\0';
		return;
	}

	out[0] = '\0';
}

static int spawn_child(const char *self, const char *mode, char *const envp[])
{
	char *argv[3];
	pid_t pid;
	int status = 0;

	argv[0] = (char *)self;
	argv[1] = (char *)mode;
	argv[2] = NULL;

	/* Do not duplicate buffered output into the fork. */
	fun_console_flush();

	pid = fork();
	if (pid < 0) {
		fun_console_write("      ");
		fun_console_write(mode);
		fun_console_write_line(": fork failed");
		return -1;
	}
	if (pid == 0) {
		execve(self, argv, envp);
		/* 127 = the child could not even start (e.g. execve E2BIG). */
		_exit(127);
	}

	if (waitpid(pid, &status, 0) < 0) {
		fun_console_write("      ");
		fun_console_write(mode);
		fun_console_write_line(": waitpid failed");
		return -1;
	}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		child_status(mode, status);
		return -1;
	}
	return 0;
}

void fun_test_env_fallback_run(int argc, const char **argv, int *passed,
							   int *failed)
{
	char self[4096];
	char *envp[ENVP_CAPACITY];
	struct BlockLayout layout;
	int ok;

	if (argc > 1 && argv[1] &&
		fun_string_compare(argv[1], "--child-big") == 0) {
		child_big();
		finish_child();
	}
	if (argc > 1 && argv[1] &&
		fun_string_compare(argv[1], "--child-cut") == 0) {
		child_cut();
		finish_child();
	}
	if (argc > 1 && argv[1] &&
		fun_string_compare(argv[1], "--child-small") == 0) {
		child_small();
		finish_child();
	}
	if (argc > 1 && argv[1] && fun_string_length(argv[1]) >= 8 &&
		fun_memory_compare((Memory)argv[1], (Memory) "--child-", 8).value ==
			0) {
		/* Unknown child mode: fail loudly instead of falling through and
		 * forking another generation. */
		fun_console_write(PLATFORM_TEST_RED_CROSS);
		fun_console_write("   unknown child mode ");
		fun_console_write_line(argv[1]);
		fun_console_flush();
		_exit(2);
	}

	fun_test_platform_report("test_env_lookup_rejects_invalid_arguments",
							 test_env_lookup_rejects_invalid_arguments(),
							 passed, failed);

	resolve_self(argc > 0 ? argv[0] : NULL, self, sizeof(self));

	/* Entries past/across the historical 64 KiB boundary. */
	ok = build_straddle_block(envp, &layout) == 0;
	ok = ok && layout.entry_offset == LAYOUT_64K_BOUNDARY - 10;
	ok = ok && layout.inside_nul_offset == LAYOUT_64K_BOUNDARY - 11;
	ok = ok && layout.total > LAYOUT_64K_BOUNDARY;
	if (!ok)
		fun_console_write_line("      straddle block layout mismatch");
	ok = ok && spawn_child(self, "--child-big", envp) == 0;
	fun_test_platform_report("test_env_fallback_straddling_name", ok, passed,
							 failed);

	/* A 200-byte value crossing the boundary. */
	ok = build_cut_block(envp, &layout) == 0;
	ok = ok && layout.entry_offset == LAYOUT_64K_BOUNDARY - 50;
	ok = ok && layout.total > LAYOUT_64K_BOUNDARY;
	if (!ok)
		fun_console_write_line("      cut block layout mismatch");
	ok = ok && spawn_child(self, "--child-cut", envp) == 0;
	fun_test_platform_report("test_env_fallback_straddling_value", ok, passed,
							 failed);

	/* Small block including a 2000-byte variable. */
	{
		size_t name_len = sizeof(LONG_NAME) - 1;
		size_t entry_size = sizeof(LONG_NAME) + LONG_VALUE_CHARS + 1;
		MemoryResult long_mem = fun_memory_allocate(entry_size);
		ok = fun_error_is_ok(long_mem.error) && long_mem.value != NULL;
		if (ok) {
			Memory allocated = long_mem.value;
			char *long_entry = (char *)allocated;
			(void)fun_memory_fill(allocated, entry_size,
								  (uint64_t)'z' * 0x0101010101010101ULL);
			fun_memory_copy((Memory)(LONG_NAME), (Memory)(long_entry),
							name_len);
			long_entry[name_len] = '=';
			long_entry[name_len + 1 + LONG_VALUE_CHARS] = '\0';

			char *small_envp[4];
			small_envp[0] = (char *)FIRST_ENTRY;
			small_envp[1] = long_entry;
			small_envp[2] = (char *)ASAN_OPTIONS_ENTRY;
			small_envp[3] = NULL;
			ok = spawn_child(self, "--child-small", small_envp) == 0;
			(void)fun_memory_free(&allocated);
		}
	}
	fun_test_platform_report("test_env_fallback_small_block", ok, passed,
							 failed);

	/* Stream-parser callback tests. */
	fun_test_platform_report("test_env_stream_chunk_boundary_name",
							 test_env_stream_chunk_boundary_name(), passed,
							 failed);
	fun_test_platform_report("test_env_stream_chunk_boundary_separator",
							 test_env_stream_chunk_boundary_separator(), passed,
							 failed);
	fun_test_platform_report("test_env_stream_chunk_boundary_value",
							 test_env_stream_chunk_boundary_value(), passed,
							 failed);
	fun_test_platform_report("test_env_stream_chunk_boundary_terminator",
							 test_env_stream_chunk_boundary_terminator(),
							 passed, failed);
	fun_test_platform_report("test_env_stream_partial_reads",
							 test_env_stream_partial_reads(), passed, failed);
	fun_test_platform_report("test_env_stream_eof_in_value",
							 test_env_stream_eof_in_value(), passed, failed);
	fun_test_platform_report("test_env_stream_single_char_name",
							 test_env_stream_single_char_name(), passed,
							 failed);
	fun_test_platform_report("test_env_stream_reader_error",
							 test_env_stream_reader_error(), passed, failed);
	fun_test_platform_report("test_env_stream_invalid_arguments",
							 test_env_stream_invalid_arguments(), passed,
							 failed);
}
