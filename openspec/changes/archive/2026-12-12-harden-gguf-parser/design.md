# Design

## Context

See `proposal.md` for motivation. The reader parses three structures from a
read-only mapping: the kv table, the tensor info table, and the token string
array (lazily). All three advance `const uint8_t *` cursors with `p + n > end`
checks. That idiom is unsafe twice over: the addition itself can wrap (UB) for
file-controlled 64-bit lengths, and several reads (value type, tensor dims,
offsets) happen before any check. The mapping backend also means the mapping
length equals `st_size` on Linux, so a read past the last byte of a page-aligned
file is a `SIGBUS`, not a benign over-read.

Spike evidence (recorded during explore):

- A 24-byte header with one kv entry (empty key, string value, declared length
  `1 << 40`) crashes `fun_gguf_open` with access violation `0xC0000005`: the
  string skip returns `NULL` and the zero-skip loop dereferences it.
- The same 24-byte fixture yields `data_start=32 > 24`, so `raw_size` prints as
  `-8` when viewed as `int64_t`.
- A declared key length of `UINT64_MAX` is accepted (`p + klen` wraps) and the
  parser returns a handle with `data_start=64`.
- The real GPT-OSS fixture opens with `data_start=13007424` and
  `raw_size=12096558336`; its kv table ends exactly at the first tensor name
  length (`0x0d 0x00 ...`). There is no padding between the kv table and the
  tensor info table.
- The GPT-OSS fixture has no `general.alignment` entry (35 kvs: strings,
  uint32, float32 and flat arrays of string (type 8) and int32 (type 5), so it
  exercises the default of 32. Its `data_start` is exactly
  `round_up(13007396, 32)`.
- That model contains only F32 (0), Q8_0 (8) and MXFP4 (39) tensors with 1-3
  dimensions, and no demo or test asks for the size of any other type.
- `fun_gguf_get_metadata_string` has zero callers in the repository (only its
  declaration and definition). Its unterminated-pointer hazard is pre-existing
  and is filed as follow-up issue #21; this change does not redesign it.

## Goals / Non-Goals

**Goals:**

- Every cursor advance in the reader is justified by bytes remaining in the
  mapping, including wrapping-length cases.
- The GPT-OSS fixture keeps its observable behavior (same `data_start`, raw
  size, tensor count and metadata values). The 24-byte close fixture keeps
  opening and closing; its `data_start`/`raw_size` change from the current
  wrapping values (`32`/`(uint64_t)-8`) to `24`/`0`, which is the fix.
- Regression tests run without a model file on Windows and Linux.
- Linux is a required gate: it is the only platform where the backend maps
  exactly `st_size`, so over-reads can fault there.

**Non-Goals:**

- No change to `arch/gguf` mapping backends or the freestanding demos.
- No change to public API signatures or result types.
- No redesign of `fun_gguf_get_metadata_string` (follow-up #21).
- No validation of caller-supplied arguments to the `_range` dequant functions
  (`elem_start`/`elem_count` are not file-controlled); the no-read-past-mapping
  guarantee for tensor data covers the tensor's file-declared offset and size.

## Decisions

### Bounds helper instead of a cursor struct

Add one static predicate and use it before every read/advance:

```c
static int fits(const uint8_t *p, const uint8_t *end, uint64_t n)
{
    return p <= end && (uint64_t)(end - p) >= n;
}
```

`p <= end` keeps `end - p` from going negative, and the subtraction-then-compare
form never overflows. A `{ p, end }` cursor struct would be cleaner in the
abstract but touches every function signature and obscures the diff; the helper
keeps the change reviewable against the existing structure. All advances are
guarded, so the invariant `data <= p <= end` holds for every walker.

### Errors instead of truncation-tolerant parsing

`skip_str` and `skip_value` return `NULL` on any insufficient bytes or on a
value type they cannot skip (unknown scalar type, array element type 9, unknown
array element type). `fun_gguf_open` turns `NULL` into
`ERROR_CODE_GGUF_PARSE_ERROR` through a single cleanup path, so the `NULL` never
flows onward as a cursor. Previously an unknown `vtype` fell out of the `switch`
unchanged, leaving the cursor mid-entry and producing garbage metadata; an array
of arrays skipped only the header. Both are correctness bugs, so rejecting them
is the safe behavior.

### Drop the zero-skip between kv and tensor tables

The GGUF v3 format definition (external reference: `ggml-org/ggml` repository,
`docs/gguf.md`, file layout: header, metadata kv pairs, tensor info, then
aligned tensor data) specifies no padding between the kv and tensor info tables,
and the real fixture confirms the kv table ends at the first tensor name length.
The zero-byte skip only tolerates padding the format does not define, and it
misparses any tensor name whose length is a multiple of 256 (low byte zero).
Removing it also removes a dereference site that the current `break` leaves
reachable.

To make the rule testable, a zero-length tensor name is rejected as a parse
error. Eight or more zero bytes between the tables therefore read as an entry
with a zero-length name and are rejected deterministically. A shorter run of
zero bytes is indistinguishable from a corrupted name length and is not valid
GGUF either; it either exceeds the mapping (parse error) or matches no query.

### Token cache lives in the file handle

`fun_gguf_get_token_string` currently keeps `cached_vp`/`cached_total`/
`cached_p`/`cached_pos` in function statics keyed by `GGufFile *`. `fun_gguf_close` frees the
struct, and both allocators can hand the same address to the next open, so a
sequential open/query/close/open reuses a cache pointing into the previous
mapping. Move those four cache fields (`vp`, `total`, `pos`, `p`) into
`GGufFile` and initialise them on open; the static `cached_f` field disappears.
The accessor casts away `const` for its private cursor state, which keeps the
public signature unchanged. Forward and rewind walks get the same `fits`
guards.

### Validate tensor ranges at query time

`fun_gguf_open` cannot cheaply validate every tensor against the data section
without duplicating the dimension/size logic, and the info table is already
bounds-checked there. Instead `find_tensor_info` (shared by offset, size and
type queries) parses the dimension product with an overflow check, computes the
byte size with checked arithmetic, and rejects entries where
`offset > raw_size` or `size > raw_size - offset`. Since dequantization starts
from `fun_gguf_get_tensor_offset` and sizes its work from
`fun_gguf_get_tensor_size`, this closes the read-past-mapping path for
file-controlled offsets.

Rejection applies only to the queried tensor: a name whose entry is out of
range behaves like a missing tensor (`ERROR_CODE_GGUF_TENSOR_NOT_FOUND`) and
does not abort queries for other names, which are re-walked from the table
start each time. A tensor before the offending entry also stays queryable.

Byte sizes keep their current values for the supported types:

| Type | Size |
| --- | --- |
| F32 | `total * 4` |
| F16 | `total * 2` |
| Q8_0 | `ceil(total / 32) * 34` |
| MXFP4 | `ceil(total / 32) * 17` |
| other | `0` (unknown to this reader) |

The previous default branch produced an arbitrary "4 bytes per 32 values plus a
34-byte block" number for unsupported types; nobody consumes it, and reporting
zero avoids inventing a size. This is a stated spec change, not an accident.

### Clamp `data_start` and validate alignment

`general.alignment` is read with the existing uint32 metadata accessor. When it
is present as a uint32, zero means the default 32, and any other value must be a
power of two; anything else is a parse error. A value stored under a different
type is treated as absent (default 32), matching the accessor's contract. There
is no upper bound: a large power of two is valid, and the clamp makes the data
section empty, after which tensor queries fail as out of range.

After rounding `meta_end` up, `data_start` is clamped to `mapped_size`.
`fun_gguf_get_raw_size` is then `mapped_size - data_start >= 0` by
construction. The minimal 24-byte fixture rounds to 32, clamps to 24, and
reports a zero-sized data section, which keeps the existing Linux close test
valid.

### Test layout

`tests/gguf` currently owns two suites: a Windows-only model-dependent suite
(`test_gguf.c`) and a Linux-only mmap-close suite (syscalls, `/proc/self/maps`).
Add a model-free suite that writes crafted fixtures with `stdio` (portable, no
platform guards; this is test scaffolding, not freestanding library code) and
asserts open/query outcomes:

- `test_gguf_malformed.c` — shared fixture builder plus
  `fun_gguf_run_malformed_tests()`, returning a failure count.
- `test_gguf_suites.h` — test-only declarations of
  `fun_gguf_run_malformed_tests()` and `fun_gguf_run_model_tests()`.
- `test_main_windows-amd64.c` — runs the malformed suite, then runs the model
  suite when `../../models/openai_gpt-oss-20b-MXFP4.gguf` exists.
- `test_gguf_close_linux.c` — keeps the close check and also runs the malformed
  suite, so both Linux suites share the single `test` binary the runner
  executes.
- `test_gguf.c` — unchanged assertions, exposed as
  `fun_gguf_run_model_tests()`; its `main` moves to the Windows main.

Both build scripts compile the shared malformed source, keeping the
`tests`-only, no-`#ifdef` rule.

## Risks / Trade-offs

- Stricter parsing rejects pathological files that previously "opened" with
  garbage metadata → documented in the spec delta; the real model and the
  minimal fixture are covered by tests.
- Removing the zero-skip could reject files from writers that pad between kv
  and tensor tables → the format defines no padding and no such writer is
  supported here; the error is explicit rather than a silent misparse.
- Per-query range validation re-walks the tensor table (up to `tensor_count`
  entries) → the table is small relative to file I/O; the real 459-tensor model
  opens in milliseconds.
- Unsupported tensor types now report size 0 instead of a garbage value →
  stated in the proposal/spec; no in-repo consumer queries them.
- `fun_gguf_get_metadata_string` remains an unterminated pointer → pre-existing,
  zero in-repo callers, tracked as #21; the new tests do not use it.
- The dequant helpers size writes from the file's declared tensor size with no
  output-capacity argument, and `demos/gpt-demo` sizes buffers from fixed model
  shapes → pre-existing, tracked as #22; the no-read-past-mapping guarantee in
  this change covers the source side only.
- `demos/gguf-probe` hand-parses the same tables without bounds checks →
  pre-existing dev tool, tracked as #23.

## Migration Plan

No data migration. Consumers of previously accepted invalid files must fix the
file; consumers of valid files see no change. Rollback is a revert of
`src/gguf/gguf.c` and `tests/gguf`.

## Open Questions

None.