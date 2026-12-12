# Tasks

## 1. Metadata string length and tensor element count

- [x] 1.1 Add `uint64_t *out_len` to `fun_gguf_get_metadata_string` in the header (document not NUL-terminated, NULL skips) and return the validated value length from `src/gguf/gguf.c`.
- [x] 1.2 Add `fun_gguf_get_file_size` and `fun_gguf_get_tensor_elements` accessors; extend `find_tensor_info` with the dimension product and make all four of its out parameters NULL-safe.

## 2. Dequant capacity and element ranges

- [x] 2.1 Add `uint64_t out_capacity` to all five dequant helpers; use `fun_gguf_get_tensor_elements` and return `ERROR_CODE_BUFFER_TOO_SMALL` before any write.
- [x] 2.2 Write exactly the declared element count, skipping the Q8_0/MXFP4 block-padding tail.
- [x] 2.3 Bounds-check both `_range` helpers against the tensor element count and the capacity; make the MXFP4 range honor an intra-block `elem_start`.

## 3. GGUF tests

- [x] 3.1 Add malformed-fixture tests for the metadata string ending at the mapping end, with and without a following kv, plus NULL `out_len`.
- [x] 3.2 Add dequant capacity tests (F32, Q8_0, MXFP4): exact capacity succeeds, one less fails with no write, padded tail untouched.
- [x] 3.3 Add range tests: out-of-bounds range rejected, capacity-too-small rejected, MXFP4 intra-block range matches full dequant.
- [x] 3.4 Update `tests/gguf/test_gguf.c` call sites for the new signatures, assert `fun_gguf_get_file_size`, and assert `fun_gguf_get_tensor_elements` for the fixed GPT-OSS tensors (`output_norm.weight` 2880, `blk.0.attn_q.weight` 11796480, `blk.0.ffn_gate_exps.weight` 265420800).
- [x] 3.5 Extend `test_unsupported_tensor_type` to assert the element count is still returned while the byte size is 0.

## 4. gpt-demo shape validation

- [x] 4.1 Add `tensor_bytes` and `expect_tensor` helpers (type + exact element count + derived byte size) and validate every consumed tensor against the fixed config.
- [x] 4.2 Make `model_load` return `bool` (memset first) and reject a mis-shaped model before allocating or writing; update `main.c` cleanup and exit code.
- [x] 4.3 Pass the known capacity to every dequant call and check the result.
- [x] 4.4 Build and run the demo against the GPT-OSS fixture; confirm greedy output is unchanged.

## 5. gguf-probe bounds-checked walk

- [x] 5.1 Add an optional file-path argument and a checked cursor (`cur_u32`, `cur_u64`, `cur_bytes`, `cur_skip`, `skip_value`); remove the pre-tensor-table zero skip; print tensor names through a `min(nlen, sizeof(buf)-1)` NUL-terminated copy and run the `blk.` detection on that copy.
- [x] 5.2 Guard every kv/tensor advance, the post-metadata zero scan, the Q8 sample reads and the raw-half read (subtraction form); open through `fun_gguf_open` and exit non-zero on a rejected file.
- [x] 5.3 Build the probe; regenerate `demos/gguf-probe/_names.txt` from the GPT-OSS fixture and confirm the only change is the removed trailing control byte on the name lines. Generate throwaway truncated, accepted-bad-offset and accepted kv-at-EOF fixtures with a temp-directory byte script and verify the probe exits non-zero cleanly on the truncated file and does not fault on the other two.

## 6. Verification

- [x] 6.1 Run `tests/gguf` on Windows and Linux (WSL).
- [x] 6.2 Vendor into `../fundamental-cli` and run its smoke test.
- [x] 6.3 Run `openspec validate harden-gguf-followups`, archive, commit and push.