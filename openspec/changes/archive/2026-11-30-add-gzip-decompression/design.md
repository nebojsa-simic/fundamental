# Design

## Context

See proposal.md — Why. The library has no compression module. Existing modules
follow a freestanding style: caller-allocated buffers, `CanReturnError` result
types, error codes in `error.h`, and platform code only under `arch/`. This
change is pure computation and needs no platform code.

Spike (execution): a local `gzip -c` fixture of `"hello world"` decompressed
correctly with `gzip -dc`, confirming the toolchain can generate reference
fixtures for tests. Fixtures are embedded as byte arrays so tests have no
external tool dependency.

## Goals / Non-Goals

**Goals:**
- One DEFLATE inflate implementation shared by raw, zlib, and gzip framings.
- Decode-only, heap-free, caller-buffered.
- Frame validation (Adler-32 for zlib; CRC-32 + ISIZE + FHCRC for gzip).
- A dispatcher so future codecs (brotli, zstd, lz4) are additive.

**Non-Goals:**
- Compression/encoding.
- Streaming decompression; the caller provides one buffer and the whole output
  is produced in one call.
- Archives larger than available memory.
- Concatenated multi-member gzip (rejected; single member only) and zlib preset
  dictionaries (rejected).
- Linux build/test in this change (Windows only, per the request).

## Decisions

### One inflate core, thin framings
Implement raw DEFLATE (RFC 1951) once in `inflate.c`. `zlib.c` validates the
2-byte header and Adler-32 trailer (rejecting FDICT); `gzip.c` parses the gzip
header (magic, method, flags, MTIME, XFL, OS, optional FEXTRA/FNAME/FCOMMENT and
FHCRC) and the trailer (CRC-32, ISIZE). Reserved FLG bits 5-7 must be zero, and
any bytes after the single member's trailer are rejected. Rationale: avoids
three Huffman decoders; zlib/gzip become small wrappers.

### Output buffer is the history window
Inflate writes decoded bytes directly into the caller output buffer and
resolves length/distance copies by reading previous bytes from that same
buffer. Because the whole output is retained for the call, no separate 32 KiB
ring buffer is needed. Bounds are checked before every write. Consequence: the
output buffer must be large enough to hold the entire result; there is no
separate history store.

### Required-size reporting
There is no exact required-size computation. If the output buffer fills,
inflate returns `ERROR_CODE_BUFFER_TOO_SMALL` without a success length and
without promising a required size (computing the exact remainder would need a
second pass and a separate 32 KiB window). Callers that need a size use the
gzip ISIZE hint via `fun_compression_uncompressed_size`, which supports only
GZIP; raw DEFLATE and zlib return `ERROR_CODE_COMPRESSION_UNSUPPORTED` for the
size query. Alternative (a size-only pre-pass) was rejected as extra complexity
outside this issue's scope.

### Dispatcher by enum
`fun_compression_decompress(FunCompressionFormat, ...)` switches on
`RAW_DEFLATE`, `ZLIB`, `GZIP`; unknown values return
`ERROR_CODE_COMPRESSION_UNSUPPORTED`. Rationale: callers depend on one entry
point; adding a codec later is a new enum value + branch.

### Error precedence and partial output
Structural errors (invalid header/block, truncation, output overflow) are
reported when they occur during decoding and take precedence. Trailer
checksums (Adler-32, CRC-32, ISIZE) are evaluated only after a complete
decode; the gzip header checksum (FHCRC) is validated while parsing the
header. On any failure the caller must ignore the output buffer contents.

### Checksums
CRC-32 (IEEE) uses an immutable compile-time `static const` 256-entry table;
Adler-32 is a running sum. Rationale: fast, thread-safe (no mutable static),
dependency-free.

## Risks / Trade-offs

- **Malformed Huffman tables / over-subscribed codes** → validate code lengths
  before building decode tables; reject with `ERROR_CODE_COMPRESSION_INVALID_DATA`.
- **Output overflow / copy distance beyond written data** → check remaining
  capacity and distance against bytes already written.
- **ISIZE is modulo 2^32** → validated against the low 32 bits of the actual
  length; documented as a hint.
- **Whole-output-in-memory only** → acceptable per non-goals; documented.
- **No Linux QA** → code is platform-neutral; Windows-only scripts and QA, as
  explicitly requested for this change.