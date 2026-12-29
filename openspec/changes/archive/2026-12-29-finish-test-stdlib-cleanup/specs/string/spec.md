# Spec Delta: string

## ADDED Requirements

### Requirement: Hex decoding operation

`fun_string_from_hex(String hex, uint8_t *output, size_t output_size)` SHALL
decode contiguous hexadecimal text into bytes and return the decoded byte
count in `.value`. It SHALL accept `0-9`, `a-f` and `A-F` only, with no `0x`
prefix, whitespace or separators. It SHALL validate the whole input before
writing any byte and use no allocation or C stdlib calls.

#### Scenario: Decode lowercase and uppercase hex

- **WHEN** `fun_string_from_hex("48656c6C6f", output, 16)` is called
- **THEN** the call succeeds with result value `5`
- **AND** `output` contains `48 65 6c 6c 6f` (the bytes for `Hello`)

#### Scenario: Empty input succeeds with zero bytes

- **WHEN** `fun_string_from_hex("", output, sizeof(output))` is called with a non-null output buffer
- **THEN** the call succeeds with result value `0`
- **AND** no byte in the output buffer is modified

#### Scenario: Invalid digit is rejected

- **WHEN** `fun_string_from_hex()` is called with a non-hex character such as `g`, a `0x` prefix, whitespace, a separator or a sign
- **THEN** it returns `ERROR_CODE_INVALID_ARGUMENT` with result value `0`
- **AND** no byte in the output buffer is modified

#### Scenario: Odd length is rejected

- **WHEN** `fun_string_from_hex()` is called with an odd number of hexadecimal characters
- **THEN** it returns `ERROR_CODE_INVALID_ARGUMENT` with result value `0`
- **AND** no byte in the output buffer is modified

#### Scenario: Invalid input after valid prefix writes nothing

- **WHEN** `fun_string_from_hex("00ffzz", output, sizeof(output))` is called
- **THEN** it returns `ERROR_CODE_INVALID_ARGUMENT` with result value `0`
- **AND** `output` is byte-identical to its state before the call

#### Scenario: Insufficient output buffer writes nothing

- **WHEN** `fun_string_from_hex("00112233", output, 3)` is called
- **THEN** it returns `ERROR_CODE_BUFFER_TOO_SMALL` with result value `0`
- **AND** no byte in the output buffer is modified

#### Scenario: Null input or output is rejected

- **WHEN** `fun_string_from_hex()` is called with a NULL `hex` or a NULL `output`
- **THEN** it returns `ERROR_CODE_INVALID_ARGUMENT` with result value `0`
- **AND** no memory is accessed through the null pointer
