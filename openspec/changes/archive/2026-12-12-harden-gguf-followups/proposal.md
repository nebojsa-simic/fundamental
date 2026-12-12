# Proposal

## Why

The security review of the GGUF parser hardening (#20) surfaced three
pre-existing gaps, consolidated in issue #24. None are regressions, but each can
turn a crafted model file into an out-of-bounds access or a process fault:

- `fun_gguf_get_metadata_string` returns an unterminated pointer into the
  mapping, so a NUL-terminating consumer can read past the mapped file.
- The dequant helpers size their writes from the file's declared tensor shape,
  and `gpt-demo` trusts its hard-coded shapes, so a mis-shaped tensor overflows
  a heap buffer. Q8_0/MXFP4 also write up to 31 padding values past the declared
  element count.
- `demos/gguf-probe` re-implements the kv/tensor walk with unchecked advances
  and an unchecked sample offset, so a file that `fun_gguf_open` accepts can
  still make it read outside the mapping.

## What Changes

- **BREAKING** `fun_gguf_get_metadata_string` takes a `uint64_t *out_len` out
  parameter (matching `fun_gguf_get_token_string`); the returned pointer is
  documented as not NUL-terminated. Zero in-repo callers, none in
  `fundamental-cli`.
- New `fun_gguf_get_tensor_elements` and `fun_gguf_get_file_size` accessors: the
  dequant translation unit needs the dimension product, and `gguf-probe` needs
  the true mapping end.
- **BREAKING** every `fun_gguf_dequant_*` helper takes a `uint64_t out_capacity`
  (float elements). Helpers write exactly the tensor's declared element count,
  never the block-padding tail, and return `ERROR_CODE_BUFFER_TOO_SMALL` before
  writing anything if the capacity is too small.
- The `_range` dequant variants validate `elem_start`/`elem_count` against the
  tensor's element count and become true element ranges (the MXFP4 variant no
  longer ignores an intra-block start).
- `demos/gpt-demo` validates every expected tensor name, type, element count and
  implied byte size before allocating or writing any weight buffer;
  `model_load` returns a success flag and `main` exits non-zero on a mis-shaped
  model.
- `demos/gguf-probe` opens the file through `fun_gguf_open` first, walks the
  tables with a bounds-checked cursor, bounds the name prints, guards the zero
  scan and sample reads, and takes an optional file-path argument. It prints
  the same fields for a valid fixture (with the trailing control byte the old
  name print swallowed removed) and fails cleanly on a rejected file.

## Capabilities

### New Capabilities

- `gguf-probe`: bounds-checked behaviour of the `demos/gguf-probe` diagnostic
  tool on valid and malformed GGUF files.

### Modified Capabilities

- `gguf`: metadata string length contract, tensor element-count query, file
  size accessor, and dequant output-capacity contract.
- `gpt-demo`: reject a model whose tensors do not match the fixed GPT-OSS shape.

## Impact

- `include/fundamental/gguf/gguf.h`, `src/gguf/gguf.c`, `src/gguf/gguf_dequant.c`
- `tests/gguf/test_gguf_malformed.c`, `tests/gguf/test_gguf.c`
- `demos/gpt-demo/model.c`, `model.h`, `main.c`
- `demos/gguf-probe/main.c`
- No dependency or build-script changes; `fundamental-cli` vendors the sources
  but does not call the changed APIs.