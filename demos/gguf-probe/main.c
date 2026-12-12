#include "fundamental/console/console.h"
#include "fundamental/gguf/gguf.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"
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

static float half_to_float(uint16_t h)
{
	uint32_t sign = (h >> 15) << 31;
	uint32_t exp = (h >> 10) & 0x1F;
	uint32_t mant = h & 0x3FF;

	if (exp == 0) {
		if (mant == 0) {
			uint32_t zero = sign;
			return *(float *)&zero;
		}
		int e = 0;
		while (!(mant & 0x400)) {
			mant <<= 1;
			e++;
		}
		mant &= 0x3FF;
		uint32_t f32 = sign | ((uint32_t)(113 - e) << 23) | (mant << 13);
		return *(float *)&f32;
	}
	if (exp == 31) {
		uint32_t nan_bits = 0x7FC00000;
		uint32_t inf_bits = 0x7F800000;
		return mant ? *(float *)&nan_bits :
					  (sign ? -*(float *)&inf_bits : *(float *)&inf_bits);
	}
	uint32_t f32 = sign | ((exp + 112) << 23) | (mant << 13);
	return *(float *)&f32;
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

static int name_is(const uint8_t *nm, uint64_t nlen, String want)
{
	uint64_t wl = fun_string_length(want);
	if (wl != nlen)
		return 0;
	for (uint64_t i = 0; i < nlen; i++)
		if (nm[i] != (uint8_t)want[i])
			return 0;
	return 1;
}

static void print_u64(String label, uint64_t v)
{
	char buf[64];
	fun_console_write("    ");
	fun_console_write(label);
	fun_console_write(": ");
	fun_string_from_int((int64_t)v, 10, buf, 64);
	fun_console_write_line(buf);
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

static uint64_t probe_tensor_size(uint32_t type, uint64_t total)
{
	uint64_t blocks = total / 32 + (total % 32 != 0);
	switch (type) {
	case 8:
		return blocks * 34;
	case 39:
		return blocks * 17;
	case 0:
		return total * 4;
	default:
		return total * 2;
	}
}

static int readable(uint64_t fsize, uint64_t off, uint64_t n)
{
	return off <= fsize && fsize - off >= n;
}

static void print_q8(const uint8_t *base, uint64_t fsize, uint64_t abs_off,
					 String label)
{
	char buf[256];
	if (!readable(fsize, abs_off, 4)) {
		fun_console_write("    ");
		fun_console_write(label);
		fun_console_write_line(" skipped: offset outside mapping");
		return;
	}
	float d =
		half_to_float((uint16_t)(base[abs_off] | (base[abs_off + 1] << 8)));
	int8_t q0 = (int8_t)base[abs_off + 2];
	int8_t q1 = (int8_t)base[abs_off + 3];
	fun_console_write("    ");
	fun_console_write(label);
	fun_console_write(" scale=");
	fun_string_from_double(d, 6, buf, 256);
	fun_console_write(buf);
	fun_console_write(" q[0]=");
	fun_string_from_int(q0, 10, buf, 256);
	fun_console_write(buf);
	fun_console_write(" q[1]=");
	fun_string_from_int(q1, 10, buf, 256);
	fun_console_write_line(buf);
}

int cli_main(int argc, const char **argv)
{
	String path = DEFAULT_MODEL;
	if (argc > 1 && argv[1] && argv[1][0])
		path = argv[1];

	char buf[256];
	fun_console_write_line("GGUF probe");

	GGufFileHandleResult gr = fun_gguf_open(path);
	if (fun_error_is_error(gr.error)) {
		fun_console_error_line("Cannot open model file");
		return 1;
	}
	GGufFile *gguf = gr.value;

	const uint8_t *data = fun_gguf_get_file_base(gguf);
	uint64_t fsize = fun_gguf_get_file_size(gguf);
	print_u64("file size", fun_gguf_get_raw_size(gguf));

	Cursor c = { data, data + fsize };
	uint32_t magic, version;
	uint64_t n_tensors, n_kv;
	if (!cur_u32(&c, &magic) || !cur_u32(&c, &version) ||
		!cur_u64(&c, &n_tensors) || !cur_u64(&c, &n_kv))
		goto fail;

	fun_console_write("    magic=0x");
	fun_string_from_int(magic, 16, buf, 256);
	fun_console_write_line(buf);
	print_u64("version", version);
	print_u64("tensors", n_tensors);
	print_u64("kv", n_kv);

	uint64_t data_align = 0;
	for (uint64_t i = 0; i < n_kv; i++) {
		uint64_t klen;
		const uint8_t *key;
		uint32_t vt;
		if (!cur_u64(&c, &klen) || !cur_bytes(&c, klen, &key) ||
			!cur_u32(&c, &vt))
			goto fail;
		const uint8_t *value = c.p;
		if (name_is(key, klen, "general.alignment") && vt == 4 &&
			cur_fits(&c, 4))
			data_align = le32(value);
		if (!skip_value(&c, vt))
			goto fail;
	}
	print_u64("data_align key", data_align);

	uint64_t kv_end = (uint64_t)(c.p - data);
	print_u64("kv section ends (file offset)", kv_end);
	print_u64("tensor metadata starts (file offset)", kv_end);

	uint64_t emb_off = 0, out_off = 0, emb_size = 0, out_size = 0;
	uint32_t emb_type = 0, out_type = 0;
	for (uint64_t i = 0; i < n_tensors; i++) {
		uint64_t nlen;
		const uint8_t *nm;
		uint32_t ndims;
		if (!cur_u64(&c, &nlen) || !cur_bytes(&c, nlen, &nm) ||
			!cur_u32(&c, &ndims))
			goto fail;
		uint64_t total = 1;
		int overflow = 0;
		for (uint32_t d = 0; d < ndims; d++) {
			uint64_t dim;
			if (!cur_u64(&c, &dim))
				goto fail;
			if (dim != 0 && total > UINT64_MAX / dim)
				overflow = 1;
			else
				total *= dim;
		}
		uint32_t ty;
		uint64_t off;
		if (!cur_u32(&c, &ty) || !cur_u64(&c, &off))
			goto fail;
		uint64_t sz = overflow ? 0 : probe_tensor_size(ty, total);

		char name[256];
		uint64_t name_len = bounded_name(nm, nlen, name, sizeof(name));

		if (i < 3) {
			fun_console_write("    tensor[");
			fun_string_from_int((int64_t)i, 10, buf, 256);
			fun_console_write(buf);
			fun_console_write("] len=");
			fun_string_from_int((int64_t)nlen, 10, buf, 256);
			fun_console_write(buf);
			fun_console_write(" name='");
			fun_console_write(name);
			fun_console_write("' ");
			for (uint64_t bi = 0; bi < nlen && bi < 64; bi++) {
				fun_string_from_int((int64_t)nm[bi] & 0xFF, 16, buf, 256);
				fun_console_write(buf);
				fun_console_write(" ");
			}
			fun_console_write_line("");
		}
		if (name_len > 6 && name[0] == 'b' && name[1] == 'l' &&
			name[2] == 'k' && name[3] == '.' && name[4] == '0' &&
			name[5] == '.') {
			fun_console_write("    tensor[");
			fun_string_from_int((int64_t)i, 10, buf, 256);
			fun_console_write(buf);
			fun_console_write("] type=");
			fun_string_from_int((int64_t)ty, 10, buf, 256);
			fun_console_write(buf);
			fun_console_write(" name='");
			fun_console_write(name);
			fun_console_write_line("'");
		}
		if (name_is(nm, nlen, "token_embd.weight")) {
			emb_off = off;
			emb_size = sz;
			emb_type = ty;
		}
		if (name_is(nm, nlen, "output.weight")) {
			out_off = off;
			out_size = sz;
			out_type = ty;
		}
	}
	uint64_t tmeta_end = (uint64_t)(c.p - data);
	print_u64("tensor metadata ends (file offset)", tmeta_end);
	print_u64("token_embd.off", emb_off);
	print_u64("token_embd.size", emb_size);
	print_u64("token_embd.type", emb_type);
	print_u64("output.off", out_off);
	print_u64("output.size", out_size);
	print_u64("output.type", out_type);

	uint64_t align = data_align ? data_align : 32;
	uint64_t aligned_start = (tmeta_end + align - 1) / align * align;
	print_u64("aligned_start (meta_end aligned to ALIGN)", aligned_start);

	uint64_t zero_start = tmeta_end;
	while (zero_start < fsize && data[zero_start] == 0)
		zero_start++;
	print_u64("after-zero data start (file offset)", zero_start);

	fun_console_write_line("Q8 at file_offset = data_base + blob.off:");
	print_q8(data, fsize, zero_start + emb_off, "emb at zero_start+off");
	print_q8(data, fsize, aligned_start + emb_off, "emb at aligned+off");
	print_q8(data, fsize, aligned_start + out_off, "out at aligned+off");

	if (readable(fsize, aligned_start + emb_off, 4)) {
		uint16_t rd = (uint16_t)(data[aligned_start + emb_off] |
								 (data[aligned_start + emb_off + 1] << 8));
		fun_console_write("    raw half at aligned+emb: 0x");
		fun_string_from_int((int64_t)rd, 16, buf, 256);
		fun_console_write_line(buf);
	}

	fun_gguf_close(gguf);
	return 0;

fail:
	fun_console_error_line("Malformed file: table walk ran past the mapping");
	fun_gguf_close(gguf);
	return 1;
}
