# compression Specification

## Purpose

Decode-only DEFLATE decompression for raw streams, zlib streams, and gzip
streams, writing results into caller-provided buffers and validating frame
metadata.

## Requirements

### Requirement: Decompress raw DEFLATE data
The system SHALL decompress a raw DEFLATE stream (RFC 1951) containing stored,
fixed-Huffman, or dynamic-Huffman blocks, writing the decompressed bytes into a
caller-provided output buffer.

#### Scenario: Fixed or dynamic Huffman block
- **WHEN** a valid raw DEFLATE stream is decompressed into a sufficiently large buffer
- **THEN** the output bytes equal the original uncompressed data and the number of bytes written is reported

#### Scenario: Stored block
- **WHEN** a valid raw DEFLATE stream consists of uncompressed (stored) blocks
- **THEN** the output bytes equal the original data

#### Scenario: Empty DEFLATE stream
- **WHEN** a valid DEFLATE stream encodes zero output bytes
- **THEN** decompression succeeds and reports a written length of zero

### Requirement: Decompress zlib streams
The system SHALL decompress a zlib stream (RFC 1950), including its two-byte
header and Adler-32 trailer, and SHALL reject a stream whose Adler-32 does not
match the decompressed data. A stream requesting a preset dictionary (FDICT
set) SHALL be rejected.

#### Scenario: Valid zlib stream
- **WHEN** a valid zlib stream is decompressed
- **THEN** the output equals the original data and the Adler-32 is accepted

#### Scenario: Checksum mismatch
- **WHEN** a zlib stream has an Adler-32 value that does not match the decompressed data
- **THEN** decompression fails with a checksum-mismatch error

#### Scenario: Preset dictionary requested
- **WHEN** a zlib stream sets the FDICT flag
- **THEN** decompression fails with an invalid-data error

### Requirement: Decompress gzip streams
The system SHALL decompress a gzip stream (RFC 1952), including its header and
trailer, SHALL support the optional FEXTRA, FNAME, FCOMMENT, and FHCRC header
fields, SHALL validate the CRC-32 and FHCRC, and SHALL validate the ISIZE field
against the low 32 bits of the decompressed length. The input SHALL contain
exactly one gzip member; trailing bytes after the trailer SHALL be rejected.
Reserved FLG bits 5-7 SHALL be zero.

#### Scenario: Valid gzip stream
- **WHEN** a valid gzip stream is decompressed
- **THEN** the output equals the original data and the CRC-32 and ISIZE are accepted

#### Scenario: Optional header fields
- **WHEN** a gzip header includes FEXTRA, FNAME, FCOMMENT, or FHCRC fields
- **THEN** the fields are consumed and, when FHCRC is present, its checksum is validated

#### Scenario: CRC-32 mismatch
- **WHEN** a gzip stream has a CRC-32 value that does not match the decompressed data
- **THEN** decompression fails with a checksum-mismatch error

#### Scenario: Header checksum mismatch
- **WHEN** a gzip header sets FHCRC and its header CRC-16 does not match
- **THEN** decompression fails with a checksum-mismatch error

#### Scenario: Size mismatch
- **WHEN** a gzip stream's ISIZE does not match the low 32 bits of the decompressed length
- **THEN** decompression fails with a size-mismatch error

#### Scenario: Trailing bytes rejected
- **WHEN** bytes follow the single gzip member's trailer
- **THEN** decompression fails with an invalid-data error

#### Scenario: Reserved flag bits set
- **WHEN** a gzip header sets any reserved FLG bit (5-7)
- **THEN** decompression fails with an invalid-data error

### Requirement: Caller-provided output buffer
The system SHALL write all decompressed data into a caller-provided buffer,
SHALL report the number of bytes written on success, and SHALL operate using
only the caller-provided input and output buffers plus fixed-size stack state
without heap allocation. On failure the output buffer contents are unspecified.

#### Scenario: Output fits
- **WHEN** the output buffer is at least as large as the decompressed data
- **THEN** the full output is written and the written length is reported

#### Scenario: Output too small
- **WHEN** the output buffer is smaller than the decompressed data
- **THEN** decompression fails with a too-small-buffer error and does not report a success length

#### Scenario: No heap allocation
- **WHEN** the compression sources are built without the memory module
- **THEN** they still compile and link, demonstrating that decompression does not allocate from it

### Requirement: Reject malformed input
The system SHALL reject truncated or malformed compressed input with a specific
error instead of producing partial output as success. Structural errors found
during decoding SHALL take precedence over checksum validation, which runs only
after a complete decode.

#### Scenario: Truncated stream
- **WHEN** the input ends before a DEFLATE end-of-block marker or frame trailer is complete
- **THEN** decompression fails with a truncated-input error

#### Scenario: Invalid block data
- **WHEN** the input contains an invalid DEFLATE block (a reserved BTYPE, a stored-block LEN/NLEN mismatch, or a copy distance beyond the bytes already written)
- **THEN** decompression fails with an invalid-data error

#### Scenario: Structural error precedence
- **WHEN** a stream is both truncated and has a bad trailer
- **THEN** decompression fails with the truncated-input error, because structural errors are reported before checksum validation

#### Scenario: Invalid frame header
- **WHEN** a zlib header fails its method, window, or FCHECK check, or a gzip header has a bad magic or method
- **THEN** decompression fails with an invalid-data error

### Requirement: Format dispatcher
The system SHALL expose a single decompression entry point that selects raw
DEFLATE, zlib, or gzip by a format value, and SHALL reject unsupported format
values.

#### Scenario: Dispatch by format
- **WHEN** a decompression request specifies raw DEFLATE, zlib, or gzip
- **THEN** the corresponding framing is decoded

#### Scenario: Unsupported format
- **WHEN** a decompression request specifies a format the system does not implement
- **THEN** the request fails with an unsupported-format error

### Requirement: Gzip size hint
The system SHALL return the uncompressed size stored in the ISIZE field of the
single gzip member's trailer when a size hint is requested for the gzip
format, and SHALL reject non-gzip formats with an unsupported-format error for
that request.

#### Scenario: Read ISIZE hint
- **WHEN** the size hint is requested for a valid gzip stream
- **THEN** the value equals the ISIZE field from the trailer

#### Scenario: Size hint for truncated or invalid input
- **WHEN** the size hint is requested for gzip input that is too short to contain a trailer or lacks the gzip magic
- **THEN** the request fails with a truncated-input or invalid-data error

#### Scenario: Size hint for another format
- **WHEN** the size hint is requested for raw DEFLATE or zlib
- **THEN** the request fails with an unsupported-format error
