# Proposal

## Why

`demos/meta-probe` copies a GGUF metadata key and string value into a fixed
`char msg[256]` stack buffer, but the key length (`klen`) and string-value
length (`sl`) are read from the file as unbounded uint64 values and used as
loop bounds. A key or string value of 256 bytes or more smashes the stack and
faults with 0xC0000005, the exact exit code reported in issue #32.

## What Changes

- Port the bounds-checked `Cursor` reader (with `cur_u32`/`cur_u64`/
  `cur_bytes`/`cur_skip`/`skip_value`) and the `bounded_name` helper from
  `demos/gguf-probe/main.c` into `demos/meta-probe/main.c`.
- Bound the metadata key copy and the string-value copy with `bounded_name` so
  neither write exceeds the `msg[256]` buffer; an oversized key or value is
  truncated (NUL-terminated) and the probe continues, exiting 0.
- Add a defensive `fail:` label (mirrored from `gguf-probe`) that closes the
  handle and exits non-zero if the kv walk tries to advance past the mapping —
  unreachable for a file `fun_gguf_open` accepts, but it guards the walk if the
  demo's parser ever drifts from the library's checks.
- Accept an optional `argv[1]` model path override, defaulting to the current
  hardcoded `../../models/openai_gpt-oss-20b-MXFP4.gguf`.
- Make `demos/validate-demo.bat` and `demos/validate-demo.sh` detect the demo
  entry point (prefer `demo.c`, fall back to `main.c`, else report an error)
  and run the wrong-pattern and header checks against the detected file instead
  of always `demo.c`, so `main.c` demos validate cleanly.

## Capabilities

### New Capabilities

- `meta-probe`: bounds-checked behaviour of the `demos/meta-probe` diagnostic
  tool on valid and crafted GGUF files.
- `demo-validator`: entry-point detection in the demo validation scripts, so a
  `main.c` demo is checked like a `demo.c` demo.

### Modified Capabilities

None.

## Impact

- `demos/meta-probe/main.c`
- `demos/validate-demo.bat`
- `demos/validate-demo.sh`
- No library, API or dependency changes.