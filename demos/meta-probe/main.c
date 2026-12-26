#include "fundamental/console/console.h"
#include "fundamental/gguf/gguf.h"
#include "fundamental/string/string.h"
#include <stddef.h>
#include <stdint.h>

#define DEFAULT_MODEL "../../models/openai_gpt-oss-20b-MXFP4.gguf"

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
		   ((uint32_t)p[3] << 24);
}

static uint64_t le64(const uint8_t *p)
{
	return (uint64_t)le32(p) | ((uint64_t)le32(p + 4) << 32);
}

static uint16_t le16(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

/*
 * Bounds-checked reader over the mapped file. Every advance first proves the
 * bytes fit before p moves, so a file that fun_gguf_open accepts can still
 * never make the probe read past the mapping.
 */
typedef struct {
	const uint8_t *p;
	const uint8_t *end;
} Cursor;

static int cur_fits(const Cursor *c, uint64_t n)
{
	return c->p <= c->end && (uint64_t)(c->end - c->p) >= n;
}

static int cur_u32(Cursor *c, uint32_t *out)
{
	if (!cur_fits(c, 4))
		return 0;
	*out = le32(c->p);
	c->p += 4;
	return 1;
}

static int cur_u64(Cursor *c, uint64_t *out)
{
	if (!cur_fits(c, 8))
		return 0;
	*out = le64(c->p);
	c->p += 8;
	return 1;
}

static int cur_bytes(Cursor *c, uint64_t n, const uint8_t **out)
{
	if (!cur_fits(c, n))
		return 0;
	*out = c->p;
	c->p += n;
	return 1;
}

static int cur_skip(Cursor *c, uint64_t n)
{
	if (!cur_fits(c, n))
		return 0;
	c->p += n;
	return 1;
}

static int skip_str(Cursor *c)
{
	uint64_t len;
	if (!cur_u64(c, &len))
		return 0;
	return cur_skip(c, len);
}

/* Mirror the reader's value walk so the cursor advances exactly as the parser
 * does, refusing anything it would refuse. */
static int skip_value(Cursor *c, uint32_t vtype)
{
	uint32_t et;
	uint64_t n;

	switch (vtype) {
	case 0:
	case 1:
	case 7:
		return cur_skip(c, 1);
	case 2:
	case 3:
		return cur_skip(c, 2);
	case 4:
	case 5:
	case 6:
		return cur_skip(c, 4);
	case 8:
		return skip_str(c);
	case 9: {
		if (!cur_u32(c, &et) || !cur_u64(c, &n))
			return 0;
		if (et == 8) {
			for (uint64_t j = 0; j < n; j++) {
				if (!skip_str(c))
					return 0;
			}
			return 1;
		}
		uint64_t sz;
		switch (et) {
		case 0:
		case 1:
		case 7:
			sz = 1;
			break;
		case 2:
		case 3:
			sz = 2;
			break;
		case 4:
		case 5:
		case 6:
			sz = 4;
			break;
		case 10:
		case 11:
		case 12:
			sz = 8;
			break;
		default:
			return 0;
		}
		if (n > (uint64_t)(c->end - c->p) / sz)
			return 0;
		return cur_skip(c, n * sz);
	}
	case 10:
	case 11:
	case 12:
		return cur_skip(c, 8);
	default:
		return 0;
	}
}

/* Copy at most cap-1 of a length-prefixed, non-NUL-terminated name, replacing
 * control and non-ASCII bytes so a crafted name cannot inject terminal escapes.
 * Returns the copied length. */
static uint64_t bounded_name(const uint8_t *nm, uint64_t nlen, char *out,
							 uint64_t cap)
{
	if (cap == 0)
		return 0;
	uint64_t n = nlen < cap - 1 ? nlen : cap - 1;
	for (uint64_t i = 0; i < n; i++) {
		uint8_t byte = nm[i];
		out[i] = (byte < 0x20 || byte >= 0x7F) ? '.' : (char)byte;
	}
	out[n] = '\0';
	return n;
}

int cli_main(int argc, const char **argv)
{
	String path = DEFAULT_MODEL;
	if (argc > 1 && argv[1] && argv[1][0])
		path = argv[1];

	GGufFileHandleResult gr = fun_gguf_open(path);
	if (fun_error_is_error(gr.error)) {
		fun_console_error_line("open failed");
		return 1;
	}
	GGufFile *f = gr.value;

	const uint8_t *data = fun_gguf_get_file_base(f);
	uint64_t fsize = fun_gguf_get_file_size(f);

	Cursor c = { data, data + fsize };
	uint32_t magic, version;
	uint64_t n_tensors, n_kv;
	if (!cur_u32(&c, &magic) || !cur_u32(&c, &version) ||
		!cur_u64(&c, &n_tensors) || !cur_u64(&c, &n_kv))
		goto fail;
	(void)magic;
	(void)version;
	(void)n_tensors;

	char msg[256];
	for (uint64_t i = 0; i < n_kv; i++) {
		uint64_t klen;
		const uint8_t *key;
		uint32_t vt;
		if (!cur_u64(&c, &klen) || !cur_bytes(&c, klen, &key) ||
			!cur_u32(&c, &vt))
			goto fail;

		fun_console_write("    [");
		fun_string_from_int((int64_t)i, 10, msg, sizeof(msg));
		fun_console_write(msg);
		fun_console_write("] ");
		bounded_name(key, klen, msg, sizeof(msg));
		fun_console_write(msg);
		fun_console_write(" type=");
		fun_string_from_int((int64_t)vt, 10, msg, sizeof(msg));
		fun_console_write(msg);

		switch (vt) {
		case 0:
		case 1:
		case 7: {
			const uint8_t *vp;
			if (!cur_bytes(&c, 1, &vp))
				goto fail;
			fun_console_write(" val=");
			fun_string_from_int((int64_t)*(const int8_t *)vp, 10, msg,
								sizeof(msg));
			fun_console_write_line(msg);
			break;
		}
		case 2:
		case 3: {
			const uint8_t *vp;
			if (!cur_bytes(&c, 2, &vp))
				goto fail;
			fun_console_write(" val=");
			fun_string_from_int(le16(vp), 10, msg, sizeof(msg));
			fun_console_write_line(msg);
			break;
		}
		case 4:
		case 5: {
			const uint8_t *vp;
			if (!cur_bytes(&c, 4, &vp))
				goto fail;
			fun_console_write(" val=");
			fun_string_from_int((int64_t)le32(vp), 10, msg, sizeof(msg));
			fun_console_write_line(msg);
			break;
		}
		case 6: {
			const uint8_t *vp;
			if (!cur_bytes(&c, 4, &vp))
				goto fail;
			fun_console_write(" val=0x");
			fun_string_from_int((int64_t)le32(vp), 16, msg, sizeof(msg));
			fun_console_write(msg);
			fun_console_write_line("");
			break;
		}
		case 8: {
			uint64_t sl;
			const uint8_t *sp;
			if (!cur_u64(&c, &sl) || !cur_bytes(&c, sl, &sp))
				goto fail;
			fun_console_write(" val='");
			bounded_name(sp, sl, msg, sizeof(msg));
			fun_console_write(msg);
			fun_console_write_line("'");
			break;
		}
		case 9:
			if (!skip_value(&c, vt))
				goto fail;
			fun_console_write_line("");
			break;
		case 10:
		case 11:
		case 12: {
			const uint8_t *vp;
			if (!cur_bytes(&c, 8, &vp))
				goto fail;
			(void)vp;
			fun_console_write_line("");
			break;
		}
		default:
			goto fail;
		}
	}

	fun_gguf_close(f);
	return 0;

fail:
	fun_console_error_line("Malformed file: table walk ran past the mapping");
	fun_gguf_close(f);
	return 1;
}
