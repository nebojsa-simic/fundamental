# Design

## Context

`find_tensor_info` in `src/gguf/gguf.c` already validates every walk against the
mapping and computes a tensor's dimension product internally, but returns only
byte offset, byte size and type. `gguf_dequant.c` is a separate translation
unit, so the element count needs a public accessor: `find_tensor_info` gains an
out parameter and the new `fun_gguf_get_tensor_elements` exposes the product.

The dequant helpers live in `src/gguf/gguf_dequant.c` and are called only from
`demos/gpt-demo/model.c` and `tests/gguf`. The `_range` variants have no callers.
`fun_gguf_get_metadata_string` has no callers in this repository or in the
vendored `fundamental-cli` tree.

`demos/gpt-demo/model.c` hard-codes the GPT-OSS-20B config, sizes every eager
buffer from it, and does not check a single tensor query or dequant result.
`model_load` is `void`; `main` assumes success.

`demos/gguf-probe/main.c` walks the mapping with its own `le32`/`le64` and
unchecked `p += len` advances. `_names.txt` is the golden output for the
GPT-OSS fixture.

## Goals / Non-Goals

**Goals:**

- Every public read that hands out mapping-owned bytes also hands out its
  length, or is bounded internally.
- No dequant helper can write past a caller-declared capacity, and none writes
  block padding beyond the declared element count.
- `gpt-demo` refuses a model that does not match its fixed shape before any
  weight write or raw pointer use.
- `gguf-probe` cannot fault on input that `fun_gguf_open` accepts or rejects,
  and keeps its existing field list for a valid fixture.
- Cover the malformed cases with model-free fixtures under `tests/gguf`.

**Non-Goals:**

- No GGUF writer, no support for additional tensor types, no change to the
  alignment or table-placement rules from #20.
- No new chunked/streaming dequant API; the existing full-tensor and range
  helpers keep their shape.
- No GPU or performance work. `gpt-demo` remains a freestanding, fixed-shape
  demo.
- Not fixing the pre-existing `gpt-demo` teardown leak of per-layer eager
  weight buffers; unrelated to #24.

## Decisions

### 1. Length is an out parameter on the existing getter

`fun_gguf_get_metadata_string(GGufFile *f, String key, uint64_t *out_len)`
matches `fun_gguf_get_token_string`, keeps one lookup path, and cannot drift
out of sync with a separate length function. It is a breaking signature change,
acceptable because the repo and `fundamental-cli` have zero callers. The header
documents that the pointer is into the mapping and is not NUL-terminated, and
that a NULL out parameter skips the length write. `find_kv` already proves the
body fits, so the getter only writes the length it already validated.

The parser also gains `fun_gguf_get_tensor_elements(GGufFile *f, String name)`:
the dimension product is needed by the separate dequant translation unit and by
`gpt-demo`'s exact shape check, and it cannot be recovered from a Q8_0/MXFP4
byte size (which rounds up to a 32-element block). `find_tensor_info` gets an
extra out parameter; all four out parameters become NULL-safe, so existing
getters and the new accessor can pass NULL for the values they do not need. For
a tensor whose type this reader does not decode, `fun_gguf_get_tensor_elements`
still returns the dimension product while `fun_gguf_get_tensor_size` returns 0,
as the existing unsupported-type rule already states.

Alternative: a separate `_len` accessor. Rejected because it re-walks the kv
table and two functions can diverge.

### 2. Dequant writes exactly the declared element count

Each full helper calls `fun_gguf_get_tensor_elements` for `elements`, checks
`elements <= out_capacity` before touching `out`, and writes exactly `elements`
floats:

- F32: `elements` values, source length `elements * 4`.
- Q8_0: `ceil(elements/32)` blocks; full blocks of 32, then a partial tail of
  `elements % 32` values.
- MXFP4: same block walk with 16 packed bytes per block.

This removes the +31 padding write instead of forcing callers to over-allocate.
Capacity is in float elements, not bytes, matching the pointer type.

New signature pattern:
```c
CanReturnError(void) fun_gguf_dequant_f32(GGufFile *f, String name, float *out,
                                          uint64_t out_capacity);
```
`ERROR_CODE_BUFFER_TOO_SMALL` (already exists) is returned with message
`"Output buffer too small"` and no writes. `ERROR_CODE_GGUF_PARSE_ERROR` stays
for a wrong tensor type; `ERROR_CODE_GGUF_TENSOR_NOT_FOUND` for a missing or
out-of-range tensor.

### 3. Range helpers become true element ranges

Both `_range` helpers take `out_capacity`, reject `elem_count > out_capacity`
with `ERROR_CODE_BUFFER_TOO_SMALL`, and validate
`elem_start <= elements && elem_count <= elements - elem_start` using the same
subtraction style as `fits` so no pointer/size overflow is possible, where
`elements` comes from `fun_gguf_get_tensor_elements`. F32 copies `elem_count`
values from `src[elem_start + i]`. Each dequant therefore walks the tensor table
for offset, size, type and elements separately; the table is at most a few
hundred entries and dequant is not on the per-token path, so this is acceptable
under the performance non-goal.

MXFP4 currently starts at `elem_start / 32 * 17` and writes from the block
boundary, so an intra-block start silently shifts the output. New behaviour:
`out[i]` is the dequantized value of element `elem_start + i`, decoded from
`block = (elem_start + i) / 32` and slot `(elem_start + i) % 32`. The block
scale is cached while the block index does not change. Source reads stay inside
the tensor because `find_tensor_info` already validated the whole byte size.

### 4. gpt-demo validates the whole tensor set up front

`ModelConfig` constants stay in `model_load` (no separate helper) and are read by
the validation step before any allocation. A `static bool expect_tensor(GGufFile
*, String name, uint32_t type, uint64_t elements)` compares
`fun_gguf_get_tensor_type`, `fun_gguf_get_tensor_elements` and the derived
`tensor_bytes(type, elements)` exactly. The element count is the shape check;
the byte size confirms the block layout. `tensor_bytes` mirrors the parser's
block rules and returns 0 for an unsupported type.

`model_load` becomes `bool`, starts with `memset(m, 0, sizeof(*m))`, then sets
config before assigning `m->gguf`, and validates:

| Tensor | Type | Elements |
|---|---|---|
| `token_embd.weight`, `output.weight` | Q8_0 | vocab * hidden |
| `output_norm.weight` | F32 | hidden |
| `blk.N.attn_norm.weight`, `blk.N.post_attention_norm.weight` | F32 | hidden |
| `blk.N.ffn_gate_inp.weight` | F32 | n_experts * hidden |
| `blk.N.ffn_gate_inp.bias` | F32 | n_experts |
| `blk.N.attn_sinks.weight` | F32 | n_heads |
| `blk.N.attn_q.weight` | Q8_0 | n_heads*head_dim * hidden |
| `blk.N.attn_q.bias` | F32 | n_heads*head_dim |
| `blk.N.attn_k.weight`, `blk.N.attn_v.weight` | Q8_0 | n_kv_heads*head_dim * hidden |
| `blk.N.attn_k.bias`, `blk.N.attn_v.bias` | F32 | n_kv_heads*head_dim |
| `blk.N.attn_output.weight` | Q8_0 | hidden * n_heads*head_dim |
| `blk.N.attn_output.bias` | F32 | hidden |
| `blk.N.ffn_{gate,up}_exps.weight` | MXFP4 | n_experts * ffn * hidden |
| `blk.N.ffn_down_exps.weight` | MXFP4 | n_experts * hidden * ffn |
| `blk.N.ffn_{gate,up}_exps.bias` | F32 | n_experts * ffn |
| `blk.N.ffn_down_exps.bias` | F32 | n_experts * hidden |

All listed element counts are multiples of 32 for the GPT-OSS config, so
`tensor_bytes` is exact. `model_load` returns `false` before any allocation when
validation fails; `main` prints the error, closes the GGUF handle, frees the
trace allocation, and returns 1 (the tokenizer is already loaded at that point
and is left to process exit, as it is on the success path today). If a dequant
call fails later
(it should not after validation), `model_load` calls `model_free` and returns
`false`; `model_free` already guards every pointer and the memset makes partial
teardown safe.

Dequant call sites pass the known capacity (`hidden_size`, `n_experts`, ...)
and check the result.

### 5. gguf-probe keeps its walk but bounds-checks it

`fun_gguf_open` is called first; on error the probe prints
`Cannot open model file` and returns 1. An optional first argument selects the
file and defaults to the GPT-OSS fixture, so malformed fixtures can be probed
without editing the source. A local `Cursor { const uint8_t *p, *end; }` with
`cur_u32`, `cur_u64`, `cur_bytes`, `cur_skip` and a checked `skip_value` mirrors
the parser, so no advance can pass `end`. The mapping end comes from the new
`fun_gguf_get_file_size` accessor; the printed `file size` field intentionally
stays `fun_gguf_get_raw_size` so it still matches `_names.txt` (that field has
always been the data-section size — a pre-existing mislabel, not changed here).

Only the pre-tensor-table zero skip is removed (the format defines no padding
between the tables); the post-metadata zero scan that computes `after-zero data
start` remains, now guarded by `offset < file_size` before each dereference. The
Q8 sample reads and the separate raw-half read are guarded with the subtraction
form `offset <= file_size && file_size - offset >= 4` (the raw-half read needs
2 bytes but uses the same 4-byte check as the sample it accompanies).

Tensor names are length-prefixed and NOT NUL-terminated, so the probe copies
`min(nlen, sizeof(buf) - 1)` bytes into a fixed buffer, terminates it, and
prints that. The `blk.` detection loop runs on the bounded copy (or tightens its
bound to `bi + 6 <= nlen`). This removes the trailing control byte (the sibling
tensor's `ndims` low byte) the old `fun_console_write(nm)` swallowed.
`_names.txt` is regenerated to match; that control byte is the removed bug, and
the hex dump lines are unchanged. `_names.txt` remains the golden diff target.

Alternative: replace the walk with public accessors. Rejected because no public
API enumerates kv keys or dumps the tensor table, so the field list would shrink
and the golden output would no longer verify.

### 6. Tests are model-free fixtures

`tests/gguf/test_gguf_malformed.c` already builds byte-exact fixtures and runs
on both platforms. New cases:

- metadata string body ending at mapping end, with and without a trailing kv;
  assert the out length and bytes.
- F32/Q8_0/MXFP4 dequant with capacity `elements` succeeds, `elements - 1`
  returns `ERROR_CODE_BUFFER_TOO_SMALL`, and the sentinel after the declared
  count survives.
- an F32 tensor with dims `{8}` and capacity 4 is rejected before the buffer is
  written (the #22 shape).
- F32 range `start + count > elements` is rejected; MXFP4 range at a non-block
  start matches the full-tensor values at the same indices.
- `fun_gguf_get_file_size` equals the fixture length, and
  `fun_gguf_get_tensor_elements` returns the dimension product (size 0 for an
  unsupported type still has a valid element count).

`tests/gguf/test_gguf.c` passes the allocated element count as capacity.

## Risks / Trade-offs

- Breaking public API (`metadata_string`, all dequant helpers). Mitigated by
  zero in-repo and vendored callers; the change is documented in the spec.
- `gpt-demo` validation duplicates the fixed shape table in one place; if the
  demo is ever pointed at another model it will reject it. That is intended:
  the demo supports exactly this model.
- MXFP4 range is now per-element. It has no callers today, so the cost is
  theoretical; the block-scale cache keeps the common aligned case tight.
- The probe still hand-walks the tables (mirroring the parser) rather than
  using a public walk API; the spec it satisfies is bounds safety, not
  re-use. A public enumeration API is out of scope.