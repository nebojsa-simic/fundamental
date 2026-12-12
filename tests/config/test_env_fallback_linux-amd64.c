/*
 * Environment fallback regression test - Linux AMD64.
 *
 * Issue #9: the Linux env fallback in arch/config/linux-amd64/env.c read
 * /proc/self/environ into an exactly-sized 64 KiB array while asking
 * fun_platform_read_text_file() for 64 KiB, so a 64 KiB-or-larger
 * environment block made the read helper write its terminator one byte
 * past the array.
 *
 * The block is only large enough to trigger the bug when execve() supplies
 * it, so this unit re-executes the test binary with custom environment
 * blocks and checks the fallback through fun_arch_set_envp(NULL):
 *
 *   --child-big    a variable name crosses the 64 KiB cap
 *   --child-cut    a variable value crosses the 64 KiB cap
 *   --child-small  a block smaller than the cap
 *
 * A name-crossing entry and a value-crossing entry cannot share a block:
 * whichever crosses first forces every later entry past the read limit.
 *
 * The behavioural checks pass before and after the fix (both versions read
 * the same bytes); the one-byte write is detected by building this binary
 * with -fsanitize=address (see build-linux-amd64.sh and the change's
 * verification tasks). Children print advisory per-check lines and
 * _exit() with their failure count; the parent counts one result per
 * child.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "fundamental/console/console.h"
#include "fundamental/string/string.h"

#include "platform_tests.h"

/* Internal to the config module; no public header exposes them. */
extern void fun_arch_set_envp(const char **envp);
int fun_platform_env_lookup(const char *env_var_name, char *out_buf,
							size_t buf_size);

/* Mirrors ENV_FALLBACK_CAPACITY in arch/config/linux-amd64/env.c. */
#define FALLBACK_CAPACITY 65536u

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

#define CUT_NAME "FUN_ENV_FALLBACK_CUT"
#define CUT_ENTRY_PREFIX CUT_NAME "="
#define CUT_VALUE_CHARS 200u
/* The value starts 29 bytes before the cap, so exactly 29 bytes fit. */
#define CUT_EXPECTED_PREFIX 29u
#define CUT_TAIL_ENTRY "FUN_ENV_FALLBACK_CUT_TAIL=cut-tail-ok"
#define CUT_TAIL_NAME "FUN_ENV_FALLBACK_CUT_TAIL"

#define ASAN_OPTIONS_ENTRY "ASAN_OPTIONS=detect_leaks=0"
#define ABSENT_NAME "FUN_ENV_FALLBACK_ABSENT"

/* 25-byte prefix plus 'a' padding, 195 bytes total. */
#define STRADDLE_PREFIX "FUN_ENV_FALLBACK_STRADDLE_"
#define STRADDLE_NAME_CHARS 195u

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
	size_t len = strlen(text);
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
 * Block 1: FIRST, a filler, INSIDE ending 11 bytes before the cap, the
 * straddling entry starting 10 bytes before the cap, a large filler, TAIL.
 */
static int build_straddle_block(char **envp, struct BlockLayout *layout)
{
	char straddle_entry[STRADDLE_NAME_CHARS + 32];
	size_t offset = 0;
	size_t pad_len;
	size_t position = 0;
	size_t inside_start = FALLBACK_CAPACITY - 11 - strlen(INSIDE_ENTRY);

	if (inside_start <= strlen(FIRST_ENTRY) + 1)
		return -1;

	envp[position++] = g_block;
	write_entry(g_block, &offset, BLOCK_CAPACITY, FIRST_ENTRY);

	/* Filler between FIRST and INSIDE. */
	pad_len = inside_start - offset - strlen(PAD1_PREFIX) - 1;
	envp[position++] = g_block + offset;
	write_filler(g_block, &offset, BLOCK_CAPACITY, PAD1_PREFIX, pad_len, 'p');
	if (offset != inside_start)
		return -1;

	envp[position++] = g_block + offset;
	layout->inside_nul_offset = offset + strlen(INSIDE_ENTRY);
	write_entry(g_block, &offset, BLOCK_CAPACITY, INSIDE_ENTRY);
	if (offset != FALLBACK_CAPACITY - 10)
		return -1;

	build_straddle_name(straddle_entry, sizeof(straddle_entry));
	strcat(straddle_entry, "=straddle-ok");
	envp[position++] = g_block + offset;
	layout->entry_offset = offset;
	write_entry(g_block, &offset, BLOCK_CAPACITY, straddle_entry);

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
 * cap, a 200-byte CUT value crossing the cap, a named entry past the cap.
 */
static int build_cut_block(char **envp, struct BlockLayout *layout)
{
	char cut_entry[sizeof(CUT_ENTRY_PREFIX) + CUT_VALUE_CHARS + 1];
	size_t offset = 0;
	size_t pad_len;
	size_t position = 0;
	size_t cut_start = FALLBACK_CAPACITY - 50;

	envp[position++] = g_block;
	write_entry(g_block, &offset, BLOCK_CAPACITY, FIRST_ENTRY);

	pad_len = cut_start - offset - strlen(PAD3_PREFIX) - 1;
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

	(void)memset(out, 0, sizeof(out));
	if (fun_platform_env_lookup(name, out, sizeof(out)) != 0)
		return 0;
	return strcmp(out, expected) == 0;
}

static int lookup_not_found(const char *name)
{
	char out[256];

	(void)memset(out, 0, sizeof(out));
	return fun_platform_env_lookup(name, out, sizeof(out)) == -1;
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
	child_check("env_fallback_tail_beyond_capacity_not_found",
				lookup_not_found(TAIL_NAME));
	child_check("env_fallback_straddling_name_not_found",
				lookup_not_found(straddle_name));
	child_check("env_fallback_absent_name_not_found",
				lookup_not_found(ABSENT_NAME));
}

static void child_cut(void)
{
	char out[256];
	size_t i;
	int prefix_ok;
	int rc;

	fun_arch_set_envp(NULL);

	(void)memset(out, 0, sizeof(out));
	rc = fun_platform_env_lookup(CUT_NAME, out, sizeof(out));
	prefix_ok = (rc == 0 && strlen(out) == CUT_EXPECTED_PREFIX);
	for (i = 0; prefix_ok && i < CUT_EXPECTED_PREFIX; i++)
		prefix_ok = out[i] == 'c';
	child_check("env_fallback_straddling_value_prefix", prefix_ok);
	child_check("env_fallback_cut_tail_beyond_capacity_not_found",
				lookup_not_found(CUT_TAIL_NAME));
}

static void child_small(void)
{
	fun_arch_set_envp(NULL);

	child_check("env_fallback_small_block_value_found",
				lookup_equals(FIRST_NAME, FIRST_VALUE));
	child_check("env_fallback_small_block_absent_name_not_found",
				lookup_not_found(ABSENT_NAME));
}

static void finish_child(void)
{
	fun_console_flush();
	_exit(g_child_failed ? 1 : 0);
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

void fun_test_env_fallback_run(int argc, char **argv, int *passed, int *failed)
{
	char self[4096];
	char *envp[ENVP_CAPACITY];
	struct BlockLayout layout;
	int ok;

	if (argc > 1 && argv[1] && strcmp(argv[1], "--child-big") == 0) {
		child_big();
		finish_child();
	}
	if (argc > 1 && argv[1] && strcmp(argv[1], "--child-cut") == 0) {
		child_cut();
		finish_child();
	}
	if (argc > 1 && argv[1] && strcmp(argv[1], "--child-small") == 0) {
		child_small();
		finish_child();
	}
	if (argc > 1 && argv[1] && strncmp(argv[1], "--child-", 8) == 0) {
		/* Unknown child mode: fail loudly instead of falling through and
		 * forking another generation. */
		fun_console_write(PLATFORM_TEST_RED_CROSS);
		fun_console_write("   unknown child mode ");
		fun_console_write_line(argv[1]);
		fun_console_flush();
		_exit(2);
	}

	resolve_self(argc > 0 ? argv[0] : NULL, self, sizeof(self));

	/* Straddling name at the cap. */
	ok = build_straddle_block(envp, &layout) == 0;
	ok = ok && layout.entry_offset == FALLBACK_CAPACITY - 10;
	ok = ok && layout.inside_nul_offset == FALLBACK_CAPACITY - 11;
	ok = ok && layout.total > FALLBACK_CAPACITY;
	if (!ok)
		fun_console_write_line("      straddle block layout mismatch");
	ok = ok && spawn_child(self, "--child-big", envp) == 0;
	fun_test_platform_report("test_env_fallback_straddling_name", ok, passed,
							 failed);

	/* Straddling value at the cap. */
	ok = build_cut_block(envp, &layout) == 0;
	ok = ok && layout.entry_offset == FALLBACK_CAPACITY - 50;
	ok = ok && layout.total > FALLBACK_CAPACITY;
	if (!ok)
		fun_console_write_line("      cut block layout mismatch");
	ok = ok && spawn_child(self, "--child-cut", envp) == 0;
	fun_test_platform_report("test_env_fallback_straddling_value", ok, passed,
							 failed);

	/* Block smaller than the cap. */
	{
		char *small_envp[3];
		small_envp[0] = (char *)FIRST_ENTRY;
		small_envp[1] = (char *)ASAN_OPTIONS_ENTRY;
		small_envp[2] = NULL;
		ok = spawn_child(self, "--child-small", small_envp) == 0;
	}
	fun_test_platform_report("test_env_fallback_small_block", ok, passed,
							 failed);
}