# Proposal

## Why

The library has no compression support, so it cannot read gzip-compressed data
such as GitHub release source archives. `fun init` needs to decompress a
downloaded `.tar.gz` before it can extract the archive. This change adds the
decompression half (tar.gz -> tar); extraction is a separate, later change.

## What Changes

- Add a new `compression` module that decompresses DEFLATE-compressed data.
- Support three framings over one shared inflate implementation:
  - raw DEFLATE (RFC 1951)
  - zlib (RFC 1950, with Adler-32)
  - gzip (RFC 1952, with CRC-32 and ISIZE)
- Provide a small dispatcher (`fun_compression_decompress`,
  `fun_compression_uncompressed_size`) keyed by a `FunCompressionFormat`
  enum so additional codecs can be added later without changing callers.
- Decompression is caller-buffered and heap-free; a too-small output buffer
  reports a too-small-buffer error. A gzip-only size hint (ISIZE) is available
  for sizing output buffers; raw DEFLATE and zlib reject the size query.
- Add a `gzip-decompress` demo that turns an input `.tar.gz` into an output
  `.tar` using the library file I/O.

## Capabilities

### New Capabilities
- `compression`: decode-only DEFLATE/zlib/gzip decompression with
  caller-provided buffers, frame validation, and a format dispatcher.

### Modified Capabilities
<!-- None: this change introduces a new capability and does not alter existing
     spec-level behavior. -->

## Impact

- New public header: `include/fundamental/compression/compression.h`
- New sources: `src/compression/{crc32,adler32,inflate,zlib,gzip,compression}.c`
- New error codes: `ERROR_CODE_COMPRESSION_*` in `include/fundamental/error/error.h`
- New tests: `tests/compression/` (Windows)
- New demo: `demos/gzip-decompress/` (Windows)
- No changes to existing modules or APIs; no archive/tar handling in this change.
- Windows is the only build/test target for this change.