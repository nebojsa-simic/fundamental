# Tasks

## 1. Bounds-checked reader

- [x] 1.1 Add `#define DEFAULT_MODEL "../../models/openai_gpt-oss-20b-MXFP4.gguf"` and port the `Cursor { p, end }` struct with `cur_fits`, `cur_u32`, `cur_u64`, `cur_bytes`, `cur_skip`, `skip_str`, `skip_value` and `bounded_name` from `demos/gguf-probe/main.c` into `demos/meta-probe/main.c`. Verify the file still compiles with `demos/meta-probe/build-windows-amd64.bat`.
- [x] 1.2 Replace the fixed header read (`n_kv = le64(p + 16)`, `p += 24`) with cursor reads of magic, version, tensor count and kv count, and set the cursor end from `fun_gguf_get_file_size(f)`. Verify the probe still prints the same entries for a short-key/short-value fixture.

## 2. Bounded field copies

- [x] 2.1 Replace the unbounded key copy (`for j < klen msg[j] = ...; msg[klen] = 0`) with `bounded_name(key, klen, msg, sizeof(msg))` and print the NUL-terminated result. Verify an accepted file with a 600-byte metadata key prints a truncated key and exits 0 instead of faulting with 0xC0000005.
- [x] 2.2 Replace the unbounded string-value copy (`for j < sl msg[j] = ...; msg[sl] = 0`) with a bounded copy via `bounded_name` that never writes past `sizeof(msg)`. Verify an accepted file with a 600-byte string value prints a truncated value and exits 0 instead of faulting.

## 3. Fail path and path override

- [x] 3.1 Add a `fail:` label that prints `Malformed file: table walk ran past the mapping`, closes the GGUF handle and returns 1, and route every cursor failure in the kv walk to it. This is a defensive guard mirroring `gguf-probe` and is unreachable through a file `fun_gguf_open` accepts (the parser already validates the whole kv+tensor table with the same checks the cursor ports). Verify by code inspection and a clean build, and note that a truncated or malformed file is rejected by `fun_gguf_open` (the `Rejected file fails cleanly` path), not by this label.
- [x] 3.2 Route every kv advance through the cursor and READ each value for printing: `cur_u64` for the key length, `cur_bytes` for the key, `cur_u32` for the value type, then `cur_bytes` (1/2/4/8 bytes) into `vp` for scalar values with the existing `le16`/`le32`/byte logic printing them, `cur_u64` + `cur_bytes` + `bounded_name` for string values, and `skip_value` for arrays (which print a blank line, as today). Verify the control fixture still prints both entries with their values.
- [x] 3.3 Accept an optional `argv[1]` model path override defaulting to `DEFAULT_MODEL` and open through it. Verify `meta-probe.exe <crafted-path>` probes the named file.

## 4. Verification

- [x] 4.1 Rebuild with `demos/meta-probe/build-windows-amd64.bat` and run the three reproduction fixtures (see design.md — Verification fixtures): the control fixture exits 0 and prints both entries; the 600-byte key and the 600-byte string value each exit 0 WITHOUT an access violation (the oversized field is truncated). A truncated or malformed file is rejected by `fun_gguf_open` with a non-zero exit.
- [x] 4.2 Run `..\validate-demo.bat` from `demos/meta-probe` and confirm it reports `[OK] Validation passed` (no issues) — this depends on the section 5 validator fix.

## 5. Demo validator entry point

- [x] 5.1 Update `demos/validate-demo.bat` to detect the entry point (`demo.c`, else `main.c`, else error) and route the existence check, the wrong-pattern checks and the header check to the detected file using a `SRC` variable (guard so an empty `SRC` skips them, and keep the delayed-expansion/`^(` care the file already documents). Verify `cmd /c "..\validate-demo.bat"` from `demos/meta-probe` reports "Validation passed" and from `demos/console` also passes.
- [x] 5.2 Update `demos/validate-demo.sh` with the same logic (detect `demo.c`/`main.c`, route the existence, wrong-pattern and header checks to the detected file). Verify `bash ../validate-demo.sh` from `demos/gpt-demo` (a `main.c` demo) and from `demos/trace` (a `demo.c` demo) both pass.
- [x] 5.3 Verify a demo directory with neither `demo.c` nor `main.c` reports the entry-point error and exits non-zero, using a scratch directory under the temp dir (not created inside the repo).
- [x] 5.4 Re-run the meta-probe validator check from task 4.2 and mark 4.2 complete once it reports no issues.