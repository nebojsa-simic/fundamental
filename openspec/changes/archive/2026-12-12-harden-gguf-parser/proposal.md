# Proposal

## Why

`fun_gguf_open` trusts the kv and tensor tables in the model file. A malformed
file makes the parser dereference NULL (empty key + oversized string value),
walk pointers past the mapping with wrapping length arithmetic, and compute a
`data_start` beyond the mapped length so `fun_gguf_get_raw_size` underflows to a
huge value. The parser is the first thing `demos/gpt-demo` runs on a model file,
and any embedder that opens a file it did not create hits the same paths
(regression found in the security review of #19, tracked as #20).

## What Changes

- Bound every read and pointer advance in the kv and tensor table walkers by
  the end of the mapping; treat truncation as `ERROR_CODE_GGUF_PARSE_ERROR`
  instead of falling through or reading past the end.
- Make length arithmetic overflow-safe: compare `remaining = end - p` against
  the length instead of computing `p + length`.
- Reject unsupported/unknown metadata value types (including nested arrays)
  instead of silently skipping them.
- Parse the tensor info table immediately after the kv table instead of
  skipping zero bytes, so names whose length is a multiple of 256 are not
  misparsed; a zero-length tensor name is rejected.
- Clamp `data_start` to the mapped size after applying `general.alignment`, so
  `fun_gguf_get_raw_size` can never underflow. Validate that a `general.alignment`
  entry stored as a uint32 is zero (default 32) or a power of two.
- Validate tensor name/dims/type/offset reads in `find_tensor_info` and reject
  tensors whose offset or computed byte size falls outside the data section, so
  full-tensor dequantization cannot read past the mapping. Tensors of types
  this reader does not decode report a byte size of zero.
- Validate the bounded metadata walk in `find_kv` as defense in depth.
- Move the token-string cursor cache from function statics into the open file
  handle and bound the token walk, so closing one file cannot leave a stale
  cache for the next.
- Add model-free regression tests under `tests/gguf` that build malformed
  fixtures on disk and assert errors instead of crashes, on Windows and Linux;
  keep the existing model-dependent and Linux mmap-close suites.
- No public API signature changes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `gguf`: the file-open and tensor-info-query requirements gain explicit
  malformed-input behavior (bounded parsing, parse errors on truncation, no
  read past the mapping, no size underflow). Two requirements are added
  (tensor-table placement and token-string bounds). The metadata-query
  requirement is unchanged at the spec level; its internal walk is hardened
  without changing observable behavior.

## Impact

- `src/gguf/gguf.c` (parser and query paths).
- `tests/gguf/` (new shared malformed-fixture suite, Windows/Linux build scripts,
  platform mains).
- `openspec/specs/gguf/spec.md` via the change delta.
- Behavior change for previously "accepted" invalid files: truncated tables,
  unknown metadata value types, a kv→tensor boundary padded with eight or more
  zero bytes (read as a zero-length tensor name) and non-power-of-two uint32
  `general.alignment` now fail to open; out-of-range tensor offsets/sizes
  report `TENSOR_NOT_FOUND`; unsupported tensor types report size 0.
- `fun_gguf_get_token_string` no longer shares cursor state between open files.
- No changes to `arch/gguf`, freestanding demos, or the public header.