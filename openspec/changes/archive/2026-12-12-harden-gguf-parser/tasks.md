# Tasks

## 1. Bounds-safe table parsing

- [x] 1.1 Add the `fits(p, end, n)` helper (`p <= end && (uint64_t)(end - p) >= n`) and rewrite `skip_str`/`skip_value` to return `NULL` on any short read, unknown scalar type, array element type 9, or unknown array element type, using overflow-safe length checks; verify with a temporary scratch fixture that an empty-key/`1<<40`-length string returns `NULL` instead of crashing (the permanent case lands in 3.1)
- [x] 1.2 Rewrite the kv and tensor table walk in `fun_gguf_open` with `fits` guards, set the tensor table start to the byte after the last kv entry without skipping zeros, reject a zero-length tensor name, route every failure to a single cleanup that returns `ERROR_CODE_GGUF_PARSE_ERROR`, validate `general.alignment` (zero or power of two) and clamp `data_start` to `mapped_size`; verify the 24-byte fixture reports `data_start == mapped_size` and `raw_size == 0`, and that the GPT-OSS model still opens with `data_start == 13007424`, `raw_size == 12096558336` and 459 tensors
- [x] 1.3 Bound `find_kv` and the metadata getters, and bound `find_tensor_info` with checked dimension-product/byte-size arithmetic, a size of 0 for unsupported tensor types, and rejection of tensors whose offset/size leaves the data section (rejection applies only to the queried name, so other tensors stay queryable); verify metadata reads on the GPT-OSS model still return the expected values and that a fixture tensor with an out-of-range offset reports `ERROR_CODE_GGUF_TENSOR_NOT_FOUND`

## 2. Token string bounds

- [x] 2.1 Move the token cursor cache (`vp`, `total`, `pos`, `p`) from function statics into `GGufFile` (initialised on open; drop the static `cached_f`; cast away `const` in the accessor rather than changing the public signature), guard every read and advance in `fun_gguf_get_token_string` (cache setup, forward walk and rewind walk), require an array value of string elements, and return `ERROR_CODE_GGUF_PARSE_ERROR` for a short element read or out-of-range index; verify with a fixture token array that index 1 then index 0 return the expected bytes, index 2 returns an error, and a second file queried after the first is closed returns its own token

## 3. Regression tests

- [x] 3.1 Add `tests/gguf/test_gguf_suites.h` and `tests/gguf/test_gguf_malformed.c` with a portable stdio fixture builder and `fun_gguf_run_malformed_tests()` covering: minimal header succeeds with zero raw size; truncated kv table; huge key length; empty-key huge string length; unsupported value type; array whose element type is an array; truncated tensor table; huge tensor name length; zero-length tensor name; 256-byte first tensor name (zero low length byte); eight zero bytes between the kv and tensor tables rejected; out-of-range tensor offset; overflowing tensor dimensions; unsupported tensor type size 0; non-power-of-two alignment; power-of-two alignment clamped to mapping; valid fixture metadata/tensor queries; token array forward, rewind and out-of-range queries; token cache isolation across two sequential files (a regression guard that only discriminates when the allocator reuses the first handle's address — the deterministic guarantee is the per-handle field itself); verify the suite prints one check line per case and returns 0 failures on Windows
- [x] 3.2 Add `tests/gguf/test_main_windows-amd64.c` (runs the malformed suite, then the model suite only when `../../models/openai_gpt-oss-20b-MXFP4.gguf` exists), expose the model assertions as `fun_gguf_run_model_tests()` in `test_gguf.c`, and update `tests/gguf/build-windows-amd64.bat`; verify `build-windows-amd64.bat` builds and `test.exe` exits 0 with the model present
- [x] 3.3 Make `tests/gguf/test_gguf_close_linux.c` run the malformed suite in addition to the mapping check and update `tests/gguf/build-linux-amd64.sh` to compile the shared malformed source; verify in WSL (Fedora) that the script builds and the resulting `test` exits 0 — Linux is required because its backend maps exactly `st_size`
- [x] 3.4 Run `run-tests-windows-amd64.bat` (or the affected suites) and confirm all tests pass, run the Linux gguf suite in WSL, then format the touched C sources with `code-format.bat` and confirm `git status --short` has no unrelated changes

## Workflow follow-up

- Run review, QA and security review gates; fix verified findings.
- Archive the change with `openspec archive harden-gguf-parser -y` once green.
- Commit, vendor into `../fundamental-cli` + smoke test per AGENTS.md, push, close issue #20, and reference follow-up issues #21 (`fun_gguf_get_metadata_string`), #22 (dequant output capacity) and #23 (`gguf-probe` hand parser).

