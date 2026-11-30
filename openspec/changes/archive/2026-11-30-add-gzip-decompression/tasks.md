# Tasks

## 1. Module scaffolding and errors

- [x] 1.1 Add `include/fundamental/compression/compression.h` with `FunCompressionFormat`, `fun_compression_decompress`, and `fun_compression_uncompressed_size`; verify the header compiles by including it in a scratch TU.
- [x] 1.2 Add `ERROR_CODE_COMPRESSION_INVALID_DATA`, `_TRUNCATED`, `_CHECKSUM_MISMATCH`, `_SIZE_MISMATCH`, `_UNSUPPORTED` (values 305-309) and matching `ERROR_RESULT_*` statics in `include/fundamental/error/error.h`; use braced `ErrorResult` initializers (not `fun_error_result`, whose first parameter is `uint8_t`) and verify a scratch TU referencing them compiles.

## 2. Checksums

- [x] 2.1 Implement CRC-32 (IEEE) in `src/compression/crc32.c` using an immutable `static const` 256-entry table; verify against the known check value for `"123456789"` (0xCBF43926) and confirm no mutable static state.
- [x] 2.2 Implement Adler-32 in `src/compression/adler32.c`; verify against the known check value for `"Wikipedia"` (0x11E60398).

## 3. Inflate core

- [x] 3.1 Implement the DEFLATE bit reader and stored-block decoding in `src/compression/inflate.c`; verify a stored-block fixture decompresses to the expected bytes.
- [x] 3.2 Implement fixed-Huffman literal/length/distance decoding; verify a fixed-Huffman fixture decompresses correctly.
- [x] 3.3 Implement dynamic-Huffman table construction (with over-subscription checks) and decoding; verify a dynamic-Huffman fixture decompresses correctly.
- [x] 3.4 Enforce output-capacity and structural validity (reserved BTYPE=3, stored LEN/NLEN mismatch, copy distance beyond bytes already written, truncation); verify too-small, truncated, BTYPE=3, LEN/NLEN, and distance-too-far fixtures return the specific errors, that structural errors precede checksum checks, and that a too-small result does not report a success length.

## 4. Framings and dispatcher

- [x] 4.1 Implement zlib framing in `src/compression/zlib.c`: validate CMF/FLG/FCHECK, reject FDICT with `_INVALID_DATA`, and validate Adler-32; verify valid, bad-header, FDICT, and bad-Adler fixtures return the expected results.
- [x] 4.2 Implement gzip framing in `src/compression/gzip.c`: parse magic/method/flags and optional FEXTRA/FNAME/FCOMMENT/FHCRC, reject reserved FLG bits and trailing bytes after the single member's trailer, validate FHCRC, CRC-32, and ISIZE (low 32 bits); verify valid, FEXTRA, FNAME, FCOMMENT, FHCRC-bad, trailing-bytes, reserved-bits (FLG 5-7), bad-CRC, bad-size, bad-magic, and bad-method fixtures.
- [x] 4.3 Implement `fun_compression_decompress` / `fun_compression_uncompressed_size` dispatch in `src/compression/compression.c`; verify the gzip ISIZE hint is returned, the size query returns truncated/invalid errors for short/bad-magic gzip, raw/zlib size queries return `_UNSUPPORTED`, and unknown formats return `_UNSUPPORTED`.

## 5. Tests

- [x] 5.1 Add `tests/compression/test_compression.c` with embedded fixtures covering stored/fixed/dynamic DEFLATE, empty payload, invalid DEFLATE (BTYPE=3, LEN/NLEN, distance-too-far), zlib (valid/bad-header/FDICT/bad-Adler), gzip (valid/FEXTRA/FNAME/FCOMMENT/FHCRC-bad/trailing-bytes/reserved-bits (FLG 5-7)/bad-CRC/bad-size/bad-magic/bad-method), truncation, and buffer-too-small; assert the reported written length on success and that every case prints `✓` and the suite exits 0.
- [x] 5.2 Add `tests/compression/build-windows-amd64.bat` linking only the compression sources, string helpers, and console (no memory module); verify it builds and `test.exe` exits 0, and that `rg "malloc|calloc|realloc|fun_memory_allocate" src/compression` returns nothing, demonstrating decompression has no allocator dependency.

## 6. Demo

- [x] 6.1 Add `demos/gzip-decompress/demo.c` implementing `gzip-decompress <in.tar.gz> <out.tar>` using library file I/O, the gzip ISIZE hint to size the buffer, and the compression module; verify the output matches the original uncompressed bytes.
- [x] 6.2 Add `demos/gzip-decompress/build-windows-amd64.bat` and `README.md`; verify `validate-demo.bat` passes and the demo runs as documented.

## 7. Integration verification

- [x] 7.1 Run `tests/compression/build-windows-amd64.bat` + `test.exe` and the full `run-tests-windows-amd64.bat`; verify all pass.
- [x] 7.2 Run `code-format.bat` (or `clang-format`) on changed files and `openspec validate add-gzip-decompression`; verify clean.

## Workflow follow-up

- Archive `add-gzip-decompression` after review and QA are green.
- Before any push: vendor into `../fundamental-cli` and run `smoke-test-windows-amd64.bat` per AGENTS.md.
- Then start the separate `add-tar-extraction` change.