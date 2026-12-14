# Spec Delta

## ADDED Requirements

### Requirement: Streaming Feed Contract

In streaming mode the tokenizer SHALL resume from the unconsumed bytes of the caller's buffer when `fun_json_feed` extends the available length, and the yielded token sequence MUST be independent of where chunk boundaries fall.

#### Scenario: Chunked sequence equals one-shot

- **WHEN** a document is parsed once in a single buffer and again fed in fixed-size chunks of 1, 7, 16 and 64 bytes, consuming tokens until a drained `FUN_JSON_TOKEN_END` before each feed
- **THEN** the two parses agree on every token that is neither `FUN_JSON_INCOMPLETE` nor a `FUN_JSON_TOKEN_END` emitted because the window drained, comparing type, value, length, depth, parent_is_array and array_index
- **AND** no error is returned for any chunk size
- **AND** the final `FUN_JSON_TOKEN_END` of the balanced document is asserted separately by "Window exhausted after the final chunk"

#### Scenario: Token split across chunks

- **WHEN** the available length ends inside a string, an object key, a number or a literal (`true`, `false`, `null`)
- **THEN** `fun_json_next` yields a token of type `FUN_JSON_INCOMPLETE` with no error
- **AND** after `fun_json_feed` supplies the remaining bytes the same token is yielded exactly once with its completed type and value

#### Scenario: Exponent digits split across chunks

- **WHEN** `[1e123]`, `[1e-123]` or `{"n":-2.5e107}` is fed at every chunk size, including a boundary between exponent digits
- **THEN** `fun_json_next` yields `FUN_JSON_INCOMPLETE` rather than a truncated NUMBER
- **AND** after `fun_json_feed` supplies the remaining digits the NUMBER is yielded exactly once with its complete length (5 for `1e123`) and no error
- **AND** the parsed value matches the one-shot parse

#### Scenario: Root scalar at the end of a window

- **WHEN** a document is a bare root scalar such as `42` and its last digit is the final byte of the fed window
- **THEN** `fun_json_next` yields `FUN_JSON_INCOMPLETE` even though the token text is complete
- **AND** the scalar completes only after a delimiter or whitespace follows it in the window
- **AND** a caller whose input is a file containing only `42` never observes completion and must report the document incomplete at end of input

#### Scenario: Window exhausted after the final chunk

- **WHEN** every chunk of a balanced document has been fed and all of its tokens consumed
- **THEN** the next `fun_json_next` yields `FUN_JSON_TOKEN_END` with no error
- **AND** a streaming caller tells "window drained" from "document finished" only by knowing whether its own input is exhausted; no additional signal is introduced

#### Scenario: Input exhausted with a pending token

- **WHEN** the caller's input is exhausted while a token is still pending and no further bytes are fed
- **THEN** `fun_json_next` keeps yielding `FUN_JSON_INCOMPLETE` with no error
- **AND** truncation detection is the caller's responsibility, from its own end of input plus a non-empty retained window
- **AND** a streaming parse never reports `ERROR_CODE_JSON_UNTERMINATED_STRING`

### Requirement: Pending Token Rollback

Before returning `FUN_JSON_INCOMPLETE`, the tokenizer MUST restore the six values held at call entry — `_pos`, `_in_array[d]`, `_expecting_key[d]`, `_expecting_value[d]`, `_expecting_comma[d]`, `_array_index[d]` — set the pending marker, and record the resume offset as the rolled-back cursor, at or before the incomplete token's first byte. A successful resume clears the marker and resets that offset, so a later `_pos == _len` call yields `FUN_JSON_TOKEN_END`.

#### Scenario: Object key split across chunks

- **WHEN** a chunk boundary falls inside an object key
- **THEN** after refeeding, the key is yielded once with its value and length
- **AND** the value that follows the key parses without `ERROR_CODE_JSON_UNEXPECTED_TOKEN`

#### Scenario: Object value split across chunks

- **WHEN** a chunk boundary falls inside a value of an object member
- **THEN** after refeeding, the value is yielded once
- **AND** the next member key is accepted without `ERROR_CODE_JSON_UNEXPECTED_TOKEN` or `ERROR_CODE_JSON_MISSING_COMMA`

#### Scenario: Array element split across chunks

- **WHEN** a chunk boundary falls inside an array element
- **THEN** after refeeding, the element is yielded once with `parent_is_array=true`
- **AND** its `array_index` is unchanged by the re-parse and the following element increments it exactly once

#### Scenario: Comma re-executed after rollback

- **WHEN** a chunk boundary causes the re-parse to enter the array comma branch again
- **THEN** `_array_index[d]` is incremented once, not twice
- **AND** the element's `array_index` matches the one-shot parse
- **AND** the resume offset is the rolled-back cursor, at or before the element's first byte

#### Scenario: Pending token starting at offset zero

- **WHEN** the pending token begins at offset 0 of the window
- **THEN** it is still treated as pending and resumed from the rolled-back cursor at offset 0 after refeeding
- **AND** it is never mistaken for "no pending token"

#### Scenario: Pending marker cleared on resume

- **WHEN** a pending token completes after a refeed and iteration later reaches `_pos == _len`
- **THEN** `fun_json_next` yields `FUN_JSON_TOKEN_END`, not `FUN_JSON_INCOMPLETE`
- **AND** `fun_json_compact` takes the non-pending branch

### Requirement: Streaming Window Compaction

The JSON module SHALL provide `uint64_tResult fun_json_compact(FunJsonState *state)` that shifts the still-needed bytes of a streaming window to offset 0 and returns the retained byte count, so a document larger than the buffer can be parsed.

#### Scenario: Compact with no pending token

- **WHEN** `fun_json_compact` is called after all tokens of the window have been consumed and no token is pending
- **THEN** bytes from the cursor to the available length are moved to offset 0
- **AND** the returned `value` is the number of bytes retained
- **AND** tokens yielded after the next feed match the one-shot parse

#### Scenario: Compact with a pending token

- **WHEN** `fun_json_compact` is called while a token that spans the window end is pending
- **THEN** the bytes from the resume offset (`_save_pos`, at or before that token's first byte) to the available length are moved to offset 0
- **AND** the partially received token is still yielded correctly once the remaining bytes arrive

#### Scenario: Compaction with small chunks

- **WHEN** the document `{"a":[10,20,30],"b":[[1,2],[3]],"c":[{"k":1},{"k":2}]}` is parsed in chunks of 4, 8 and 64 bytes from a buffer sized to hold the whole document, with `fun_json_compact` called after each chunk's tokens
- **THEN** the token sequence matches the one-shot parse
- **AND** the retained count never exceeds the total bytes fed minus the bytes consumed

#### Scenario: Earlier value pointers are invalidated

- **WHEN** `fun_json_compact` shifts the window
- **THEN** token values already yielded from that window no longer describe their tokens
- **AND** callers must consume or copy a token's value before the next compaction

#### Scenario: Nothing left to retain

- **WHEN** the window is fully consumed with no pending token and `fun_json_compact` is called
- **THEN** the returned `value` is 0
- **AND** the next fed bytes are parsed from offset 0

### Requirement: Streaming Window Caller Protocol

After `fun_json_compact` returns `r` the caller MUST append new bytes at offset `r` and call `fun_json_feed(state, r + n)` once `n` bytes are appended. The parser cannot verify `new_len` because `FunJsonState` carries no capacity, so the caller owns the buffer bound.

#### Scenario: Append at the retained offset

- **WHEN** `fun_json_compact` returns `r` and the caller appends `n` bytes at offset `r`
- **THEN** `fun_json_feed(state, r + n)` makes exactly those `n` new bytes available from the cursor
- **AND** the next token matches the one-shot parse

#### Scenario: Growth rule

- **WHEN** `retained + bytes_read` exceeds the buffer capacity
- **THEN** the caller reallocates before appending, not only when `retained == capacity`
- **AND** `fun_json_feed` is called with the new retained-plus-appended length

#### Scenario: Null state on streaming entry points

- **WHEN** `fun_json_feed` is called with a null state pointer
- **THEN** an error result with code `ERROR_CODE_NULL_POINTER` is returned
- **WHEN** `fun_json_compact` is called with a null state pointer
- **THEN** an error result with code `ERROR_CODE_NULL_POINTER` is returned

### Requirement: Parser State Initialisation

`fun_json_init` and every internally created state MUST initialise the pending marker, pending offset and streaming flag. Both container entry points MUST initialise all four per-depth flags and `_array_index[dc]` before use: object-level tokens report `array_index == 0`, array elements keep their real index, and no flag or index is read uninitialised. `ERROR_CODE_JSON_UNTERMINATED_STRING` is non-streaming only; a streaming state reports `FUN_JSON_INCOMPLETE` even at caller EOF.

#### Scenario: Fresh init has no pending token

- **WHEN** `fun_json_init` initialises a state and the caller then feeds a document and iterates
- **THEN** the first token comes from the document's first byte with no cursor rewind
- **AND** the token sequence matches a one-shot parse

#### Scenario: Object-level array_index is deterministic

- **WHEN** object-level tokens such as KEY, STRING, NUMBER, OBJECT_START and OBJECT_END are yielded one-shot and in chunks
- **THEN** each reports `array_index == 0`
- **AND** array elements report their real zero-based index

#### Scenario: Colon-less object member is rejected deterministically

- **WHEN** `{"x""v"}` is parsed one-shot and in chunks, including with a state that previously parsed a different document
- **THEN** the colon-less member is rejected with an error result in both parses
- **AND** the outcome does not depend on stale stack content in `_expecting_value[d]`
- **AND** every per-depth flag read at that depth was written at that depth first
- **AND** one-shot and chunked parses report the same error

#### Scenario: Unterminated string in a non-mutating scan

- **WHEN** a state fabricated for `fun_json_query`, a `fun_json_query_*` extractor, `fun_json_for_each` or `fun_json_init_at_path` scans a document containing an unterminated string
- **THEN** an error result with code `ERROR_CODE_JSON_UNTERMINATED_STRING` (271) is returned
- **AND** the call reports an error instead of succeeding with a token

#### Scenario: Repeated scans agree

- **WHEN** the same failing scan is performed twice on the same unmodified data
- **THEN** both calls return `ERROR_CODE_JSON_UNTERMINATED_STRING` (271)

### Requirement: Illegal Colon Rejection

A colon MUST be accepted only as the separator between an object key and its value. A second colon, or a colon where a value or array element is expected, MUST return an error result, and a long run of colons MUST be rejected with bounded recursion rather than by exhausting the stack.

#### Scenario: Second colon is rejected

- **WHEN** `{"a"::1}`, `{"a":::1}` or `[1::2]` is parsed one-shot and in chunks
- **THEN** an error result is returned and the document is not accepted
- **AND** the one-shot and chunked parses report the same error

#### Scenario: Long colon run does not exhaust the stack

- **WHEN** `{"a"` followed by about 1,000,000 colons is parsed
- **THEN** an error result is returned
- **AND** recursion and stack use stay bounded and the process does not crash

#### Scenario: Legal separator is still accepted

- **WHEN** `{"a":1}` and nested objects with one colon per member are parsed
- **THEN** no error is returned
- **AND** tokens match the expected one-shot sequence

### Requirement: Path Initialisation Boundary Safety

`json_query_scan` MUST NOT read `_data[_pos]` when `_pos == _len`, and `fun_json_init_at_path` MUST NOT perform a depth-indexed write unless the scan landed inside a container. On such input the call MUST return an error result, `_depth` MUST stay at or below `FUN_JSON_MAX_DEPTH` (never `UINT64_MAX`), and no field before `_array_index` may be modified. An empty path never enters the query loop and is resolved by the container check.

#### Scenario: Whitespace-only document with a non-empty path

- **WHEN** `fun_json_init_at_path` is called on a document containing only whitespace with a non-empty path such as `"a"`
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned
- **AND** no read occurs at `_pos == _len`
- **AND** `_depth` is at or below `FUN_JSON_MAX_DEPTH` and never `UINT64_MAX`
- **AND** no field before `_array_index` is modified
- **AND** the error comes from the non-empty path entering the query loop and reaching the cursor guard; an empty path skips that loop

#### Scenario: Empty path over a top-level scalar

- **WHEN** `fun_json_init_at_path` is called with an empty path on `42`, `"x"` or `true`
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned
- **AND** `_depth` remains 0 and no field before `_array_index` is modified

#### Scenario: Empty path over an empty or whitespace-only document

- **WHEN** `fun_json_init_at_path` is called with an empty path on an empty document or one containing only whitespace
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned via the `token.depth == 0` check
- **AND** `_depth` is at or below `FUN_JSON_MAX_DEPTH` and never `UINT64_MAX`
- **AND** no depth-indexed field is written

#### Scenario: Malformed document with an empty path

- **WHEN** `fun_json_init_at_path` is called with an empty path on a malformed document such as `1]`
- **THEN** an error result is returned
- **AND** the call never returns `NO_ERROR` with a corrupted `_depth`
- **AND** `_depth` is at or below `FUN_JSON_MAX_DEPTH` and never `UINT64_MAX`

#### Scenario: Valid path still succeeds

- **WHEN** `fun_json_init_at_path` is called with a path that exists in a non-empty document
- **THEN** no error is returned
- **AND** the next token is the first token inside the target container