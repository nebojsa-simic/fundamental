# Spec Delta

## MODIFIED Requirements

### Requirement: GGUF file open and close

The system SHALL provide `fun_gguf_open(String path)` to memory-map a GGUF file and `fun_gguf_close(GGufFile *file)` to release resources. Parsing SHALL be bounded by the mapped length, and a malformed or truncated kv or tensor table MUST return `ERROR_CODE_GGUF_PARSE_ERROR`.

#### Scenario: Open valid GGUF file

- **WHEN** `fun_gguf_open` is called with a valid GGUF v3 file path
- **THEN** it returns a non-NULL GGufFile pointer

#### Scenario: Open invalid file

- **WHEN** `fun_gguf_open` is called with a non-GGUF file
- **THEN** it returns an error

#### Scenario: Close releases mmap

- **WHEN** `fun_gguf_close` is called on an open file
- **THEN** the memory mapping and file handles are released
- **AND** on Linux the unmap request SHALL cover the full mapped length, so the
  mapping no longer appears in the process memory map after close

#### Scenario: Freestanding close needs no libc

- **WHEN** the Linux GGUF backend is linked into a `-nostdlib` binary
- **THEN** opening and closing a file SHALL work without `open`, `fstat`,
  `mmap`, `munmap` or `close` resolving from libc

#### Scenario: Truncated kv table

- **WHEN** the declared kv count requires more bytes than the mapping holds, or
  a key length or string value length runs past the end of the mapping
- **THEN** `fun_gguf_open` returns `ERROR_CODE_GGUF_PARSE_ERROR`
- **AND** the process does not crash or read outside the mapping

#### Scenario: Truncated tensor table

- **WHEN** the declared tensor count requires more bytes than the mapping holds,
  or a tensor name length, dimension list, type or offset runs past the end of
  the mapping
- **THEN** `fun_gguf_open` returns `ERROR_CODE_GGUF_PARSE_ERROR`

#### Scenario: Unsupported metadata value type

- **WHEN** a kv entry declares a value type the reader cannot skip, including
  an array whose element type is an array or is unknown
- **THEN** `fun_gguf_open` returns `ERROR_CODE_GGUF_PARSE_ERROR`

#### Scenario: Invalid alignment metadata

- **WHEN** `general.alignment` is present as a uint32 and is neither zero nor a
  power of two
- **THEN** `fun_gguf_open` returns `ERROR_CODE_GGUF_PARSE_ERROR`

#### Scenario: Data start past end of mapping

- **WHEN** the alignment padding would place the tensor data start beyond the
  mapped length
- **THEN** the data start SHALL be clamped to the mapped length
- **AND** `fun_gguf_get_raw_size` returns zero rather than underflowing

### Requirement: GGUF tensor info query
The system SHALL provide functions to query tensor metadata by tensor name: byte offset, byte size, and GGUF type. A tensor query SHALL reject an entry whose offset or computed byte size falls outside the mapped data section.

#### Scenario: Get tensor offset
- **WHEN** `fun_gguf_get_tensor_offset` is called with a tensor name present in the file
- **THEN** it returns the byte offset of the tensor data in the file

#### Scenario: Get tensor size
- **WHEN** `fun_gguf_get_tensor_size` is called with a tensor name
- **THEN** it returns the size of the tensor in bytes

#### Scenario: Get tensor type
- **WHEN** `fun_gguf_get_tensor_type` is called with an F32 tensor name
- **THEN** it returns 0 (GGUF_TYPE_F32)

#### Scenario: Tensor out of range
- **WHEN** a tensor entry's offset plus its byte size exceeds the mapped data
  section, or its dimension product overflows 64 bits
- **THEN** the tensor query returns `ERROR_CODE_GGUF_TENSOR_NOT_FOUND`
- **AND** the full-tensor dequantization helpers SHALL NOT read outside the
  mapping for that tensor

#### Scenario: Unsupported tensor type
- **WHEN** a tensor declares a type this reader does not decode
- **THEN** `fun_gguf_get_tensor_size` returns 0

## ADDED Requirements

### Requirement: GGUF tensor table placement

The tensor info table SHALL begin at the byte immediately after the last kv entry. The reader SHALL NOT skip zero padding between the kv table and the tensor table, and a tensor entry with a zero-length name SHALL be rejected with `ERROR_CODE_GGUF_PARSE_ERROR`.

#### Scenario: Tensor table starts after the last kv entry

- **WHEN** a file's last kv entry is followed directly by the tensor table and
  the first tensor name is 256 bytes long, so the low byte of its length field
  is zero
- **THEN** the tensor is found with its declared offset and type

#### Scenario: Zero padding between the tables

- **WHEN** the last kv entry is followed by at least eight zero bytes before the
  tensor table, which the reader can only interpret as a tensor entry with a
  zero-length name
- **THEN** `fun_gguf_open` returns `ERROR_CODE_GGUF_PARSE_ERROR`

### Requirement: GGUF token string bounds

`fun_gguf_get_token_string` SHALL walk the token array inside the mapping, for both forward and rewind access orders, returning `ERROR_CODE_GGUF_PARSE_ERROR` when an element does not fit or the index is out of range. It SHALL keep its per-file cursor state isolated per open file so a closed handle's cache cannot be reused by a later file.

#### Scenario: Valid token index

- **WHEN** `fun_gguf_get_token_string` is called with an index below the token count of a well-formed token array
- **THEN** it returns the token bytes and length

#### Scenario: Token index beyond count

- **WHEN** `fun_gguf_get_token_string` is called with an index at or above the declared token count
- **THEN** it returns `ERROR_CODE_GGUF_PARSE_ERROR`

#### Scenario: Rewind access order

- **WHEN** token index 1 is queried and then index 0 for the same file
- **THEN** both queries return the correct token bytes
- **AND** no read occurs outside the mapping

#### Scenario: Token cache is per file

- **WHEN** a token query is made on a second GGUF file after the first handle was closed
- **THEN** it returns the second file's token, not a cached pointer from the first file