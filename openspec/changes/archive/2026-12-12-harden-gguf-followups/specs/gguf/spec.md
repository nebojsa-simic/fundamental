# Spec Delta

## MODIFIED Requirements

### Requirement: GGUF metadata query
The system SHALL provide functions to query metadata key-value pairs by key name: string, int32, uint32, and float32 types. The string getter SHALL also return the value length through an out parameter, because the returned pointer points into the mapping and is NOT NUL-terminated. A NULL length out parameter SHALL be accepted and SHALL skip the length write.

#### Scenario: Get metadata string
- **WHEN** `fun_gguf_get_metadata_string` is called with an existing string key and a non-NULL length out parameter
- **THEN** it returns a pointer to the value bytes and writes the byte length to the out parameter
- **AND** the returned bytes SHALL NOT be relied on to be NUL-terminated

#### Scenario: String value ends at the mapping end
- **WHEN** the last kv entry of a file is a string whose body ends exactly at the end of the mapping
- **THEN** the getter returns the body and its length without reading past the mapping
- **AND** a consumer using only the returned length SHALL stay inside the mapping

#### Scenario: NULL length out parameter
- **WHEN** `fun_gguf_get_metadata_string` is called with a NULL length out parameter
- **THEN** it returns the value pointer and writes no length

#### Scenario: Get metadata integer
- **WHEN** `fun_gguf_get_metadata_u32` is called with key "gpt-oss.block_count"
- **THEN** it returns 24

#### Scenario: Missing metadata key
- **WHEN** a metadata query is made for a key not present in the file
- **THEN** it returns an error

### Requirement: GGUF tensor info query
The system SHALL provide functions to query tensor metadata by tensor name: byte offset, byte size, element count and GGUF type. A tensor query SHALL reject an entry whose offset or computed byte size falls outside the mapped data section.

#### Scenario: Get tensor offset
- **WHEN** `fun_gguf_get_tensor_offset` is called with a tensor name present in the file
- **THEN** it returns the byte offset of the tensor data in the file

#### Scenario: Get tensor size
- **WHEN** `fun_gguf_get_tensor_size` is called with a tensor name
- **THEN** it returns the size of the tensor in bytes

#### Scenario: Get tensor element count
- **WHEN** `fun_gguf_get_tensor_elements` is called with a tensor name
- **THEN** it returns the product of the tensor's declared dimensions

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

### Requirement: Q8_0 dequantization
The system SHALL dequantize Q8_0-encoded tensors to float32 arrays.

#### Scenario: Dequant Q8_0 tensor
- **WHEN** `fun_gguf_dequant_q8_0` is called with a Q8_0 tensor name, a float32 output buffer and a capacity of at least the declared element count
- **THEN** the buffer contains the tensor data converted to float32, with each block of 32 values decompressed using its block scale

### Requirement: MXFP4 dequantization
The system SHALL dequantize MXFP4-encoded tensors to float32 arrays.

#### Scenario: Dequant MXFP4 tensor
- **WHEN** `fun_gguf_dequant_mxfp4` is called with an MXFP4 tensor name, a float32 output buffer and a capacity of at least the declared element count
- **THEN** the buffer contains unpacked float32 values, each decoded from a 4-bit sign-exponent-mantissa representation scaled by a per-block E8M0 exponent

## ADDED Requirements

### Requirement: GGUF file size accessor

The reader SHALL expose the mapped file length so callers that walk the raw mapping can bound their reads by the same end the parser uses.

#### Scenario: Reported size matches the mapping
- **WHEN** a file is opened successfully and `fun_gguf_get_file_size` is called
- **THEN** it returns the full mapped length, including the header, kv table, tensor table and data section

### Requirement: Dequantization output capacity

Every full-tensor `fun_gguf_dequant_*` helper SHALL take an output capacity in float elements. It SHALL write exactly the tensor's declared element count (the product of its dimensions) and SHALL NOT write the up-to-31 block-padding elements a Q8_0 or MXFP4 block contains beyond that count. When the capacity is smaller than the declared element count, the helper SHALL return `ERROR_CODE_BUFFER_TOO_SMALL` before writing anything.

#### Scenario: Dequantization fits the capacity
- **WHEN** a full-tensor helper is called with a capacity at least as large as the tensor's declared element count
- **THEN** it returns success and writes exactly that many floats

#### Scenario: Capacity too small
- **WHEN** a full-tensor helper is called with a capacity smaller than the tensor's declared element count
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** it writes nothing to the output buffer

#### Scenario: Padded Q8_0 or MXFP4 element count
- **WHEN** a Q8_0 or MXFP4 tensor declares an element count that is not a multiple of 32
- **THEN** the helper writes only the declared element count and leaves the remaining capacity untouched

### Requirement: F32 dequantization

The system SHALL dequantize F32 tensors to float32 arrays.

#### Scenario: Dequantize whole F32 tensor
- **WHEN** `fun_gguf_dequant_f32` is called with an F32 tensor and sufficient capacity
- **THEN** the output contains the tensor's float values in order

### Requirement: Dequantization element ranges

The `_range` dequant helpers SHALL dequantize a contiguous element range. They SHALL reject a range whose start plus count exceeds the tensor's declared element count, and SHALL reject a capacity smaller than the requested count, both before writing anything. They SHALL place the element at `elem_start` at `out[0]`.

#### Scenario: Element range is bounds checked
- **WHEN** a range helper is called with `elem_start` plus `elem_count` greater than the tensor's element count
- **THEN** it returns an error and writes nothing

#### Scenario: Range capacity too small
- **WHEN** a range helper is called with an output capacity smaller than `elem_count`
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL` and writes nothing

#### Scenario: MXFP4 range with an intra-block start
- **WHEN** a MXFP4 range starts at an element that is not a block boundary
- **THEN** `out[0]` is the dequantized value of that exact element
- **AND** subsequent outputs follow consecutive elements