# json-parser Specification

## Purpose
Streaming JSON parsing over a caller-provided buffer, extracting values without heap allocation.

## Requirements

### Requirement: JSON Parser State
The JSON module SHALL provide a stack-allocatable parser state type (`FunJsonState`) requiring no mandatory heap allocation.

#### Scenario: Stack allocation
- **WHEN** a caller declares `FunJsonState state` as a local variable
- **THEN** no calls to `fun_memory_allocate` are required before calling `fun_json_init`
- **AND** `fun_json_init` uses only the stack-allocated struct, not the heap

#### Scenario: No internal allocation during iteration
- **WHEN** `fun_json_next` is called repeatedly until end of input
- **THEN** no heap allocation occurs at any point during iteration

### Requirement: JSON Tokenizer Initialisation
The JSON module SHALL initialise a streaming tokenizer over a caller-provided mutable buffer.

#### Scenario: Successful initialisation
- **WHEN** `ErrorResult fun_json_init(FunJsonState *state, char *data, uint64_t len)` is called with a non-null state, non-null mutable buffer, and valid length
- **THEN** the tokenizer is ready to yield tokens from the buffer
- **AND** the buffer WILL BE modified in-place during tokenization (`\0` inserted at value boundaries)
- **AND** no heap allocation occurs

#### Scenario: Null state
- **WHEN** `fun_json_init` is called with a null state pointer
- **THEN** an error result with code `ERROR_CODE_NULL_POINTER` is returned

#### Scenario: Null data
- **WHEN** `fun_json_init` is called with a null data pointer
- **THEN** an error result with code `ERROR_CODE_NULL_POINTER` is returned

#### Scenario: Empty input
- **WHEN** `fun_json_init` is called with zero length
- **THEN** the tokenizer initialises successfully
- **AND** the first call to `fun_json_next` yields a token with type `FUN_JSON_TOKEN_END`

### Requirement: JSON Token Iteration
The JSON module SHALL yield one token at a time via an output parameter with `ErrorResult` return.

#### Scenario: Function signature matches TSV pattern
- **WHEN** a caller invokes `ErrorResult fun_json_next(FunJsonState *state, FunJsonToken *token)`
- **THEN** `token` is populated with type, value (String), length, depth, parent_is_array, and array_index
- **AND** the return value is `ErrorResult` — check `fun_error_is_error(err)` for parse errors
- **AND** `token.value` uses the `String` typedef (const char *) consistent with library convention

#### Scenario: Token sequence for a simple object
- **WHEN** parsing `{"key":"value"}`
- **THEN** tokens are yielded in order: OBJECT_START, KEY ("key"), STRING ("value"), OBJECT_END
- **AND** KEY and STRING depth is 1
- **AND** value pointers point into the mutated input buffer

#### Scenario: Token sequence for a nested array
- **WHEN** parsing `[[1,2],[3]]`
- **THEN** tokens include ARRAY_START(d=1), NUMBER("1",d=2), NUMBER("2",d=2), ARRAY_END(d=1), ARRAY_START(d=1), NUMBER("3",d=2), ARRAY_END(d=1)
- **AND** numbers inside the first inner array have `parent_is_array=true` and `array_index` set to 0 and 1 respectively
- **AND** the number inside the second inner array has `array_index=0`

#### Scenario: End of input
- **WHEN** `fun_json_next` is called after all tokens have been consumed
- **THEN** the returned token has type `FUN_JSON_TOKEN_END`
- **AND** the `ErrorResult` indicates no error

### Requirement: JSON Primitive Value Parsing
The JSON module SHALL parse string, number, boolean, and null values and expose them as typed tokens.

#### Scenario: String value
- **WHEN** parsing `"hello world"`
- **THEN** a STRING token is yielded with `value="hello world"` and `length=11`
- **AND** the surrounding quotes are replaced with `\0` in the buffer (tokenizer mode)

#### Scenario: Integer value
- **WHEN** parsing `42`
- **THEN** a NUMBER token is yielded with `value="42"` and `length=2`

#### Scenario: Negative number
- **WHEN** parsing `-17`
- **THEN** a NUMBER token is yielded with `value="-17"` and `length=3`

#### Scenario: Floating-point number
- **WHEN** parsing `3.14`
- **THEN** a NUMBER token is yielded with `value="3.14"` and `length=4`

#### Scenario: Boolean true
- **WHEN** parsing `true`
- **THEN** a BOOL token is yielded

#### Scenario: Boolean false
- **WHEN** parsing `false`
- **THEN** a BOOL token is yielded

#### Scenario: Null
- **WHEN** parsing `null`
- **THEN** a NULL token is yielded

### Requirement: JSON String Escape Handling
The JSON module SHALL unescape standard JSON escape sequences within string literals in-place during tokenization.

#### Scenario: Escaped quote
- **WHEN** parsing `"he\"llo"`
- **THEN** the token value is `he"llo` with length 6
- **AND** the escape sequence characters are compacted in-place

#### Scenario: Escaped backslash
- **WHEN** parsing `"a\\b"`
- **THEN** the token value is `a\b` with length 3

#### Scenario: Escaped newline
- **WHEN** parsing `"line\nbreak"`
- **THEN** the token value contains a literal newline character (byte 0x0A)

#### Scenario: Escaped tab
- **WHEN** parsing `"col1\tcol2"`
- **THEN** the token value contains a literal tab character (byte 0x09)

#### Scenario: Unicode escape
- **WHEN** parsing `"\u0041"`
- **THEN** the token value is `A` with length 1

### Requirement: JSON Error Detection
The JSON module SHALL detect and report malformed JSON with specific error codes on `fun_json_next`.

#### Scenario: Unterminated string
- **WHEN** `fun_json_next` encounters a string literal with no closing quote before end of buffer
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_UNTERMINATED_STRING` (271) is returned

#### Scenario: Invalid number format
- **WHEN** `fun_json_next` encounters a malformed number (e.g., `01` or `1.` or `1e`)
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_INVALID_NUMBER` (272) is returned

#### Scenario: Unexpected token
- **WHEN** `fun_json_next` encounters a character that does not start a valid JSON token
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) is returned

#### Scenario: Missing colon after key
- **WHEN** `fun_json_next` encounters a key name not followed by `:`
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_MISSING_COLON` (275) is returned

#### Scenario: Missing comma between elements
- **WHEN** `fun_json_next` encounters two values in an array or object without an intervening comma
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_MISSING_COMMA` (277) is returned

#### Scenario: Nesting too deep
- **WHEN** `fun_json_next` encounters nesting exceeding `FUN_JSON_MAX_DEPTH`
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_NESTING_TOO_DEEP` (273) is returned

#### Scenario: General parse error
- **WHEN** `fun_json_next` encounters any other structural violation of the JSON grammar
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

### Requirement: Path-Based Tokenizer Initialisation
The JSON module SHALL allow initialising the tokenizer at a specific path within the document via `fun_json_init_at_path`, positioning the cursor inside the target container.

#### Scenario: Function signature
- **WHEN** a caller invokes `ErrorResult fun_json_init_at_path(FunJsonState *state, char *data, uint64_t len, String path, uint64_t *base_depth)`
- **THEN** `state` is initialised with cursor positioned at the path target
- **AND** `*base_depth` is set to the depth of the target container
- **AND** `path` uses the `String` typedef (null-terminated path like `"apps.http.servers"`)

#### Scenario: Init at object key
- **WHEN** `fun_json_init_at_path` is called with path `"apps.http"`
- **THEN** the cursor is positioned at the value of key "http" inside "apps"
- **AND** `base_depth` is set to the depth of the "http" value
- **AND** the next call to `fun_json_next` yields the first token inside the "http" object

#### Scenario: Init at array index
- **WHEN** `fun_json_init_at_path` is called with path `"routes.0"` and segment "0" targets an array element
- **THEN** the cursor is positioned at the first element of the "routes" array
- **AND** `base_depth` is set to the depth of that array element

#### Scenario: Path segment not found
- **WHEN** `fun_json_init_at_path` is called with a key that does not exist in the document
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned

#### Scenario: Path segment indexes non-array
- **WHEN** `fun_json_init_at_path` is called with a numeric path segment targeting a value that is not an array
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned

### Requirement: Depth-Aware Iteration Helpers
The JSON module SHALL provide helpers that operate relative to a caller-specified depth, all returning `ErrorResult`.

#### Scenario: next_at function signature
- **WHEN** a caller invokes `ErrorResult fun_json_next_at(FunJsonState *state, uint64_t depth, FunJsonToken *token)`
- **THEN** tokens below the given depth are skipped internally
- **AND** the returned token via `*token` is the first one at or above the given depth

#### Scenario: next_at returns array end
- **WHEN** `fun_json_next_at(state, depth, &token)` is called inside an array and the next significant token is ARRAY_END at the given depth
- **THEN** the ARRAY_END token is returned via `token.type`

#### Scenario: skip_value function signature
- **WHEN** a caller invokes `ErrorResult fun_json_skip_value(FunJsonState *state)` on an OBJECT_START or ARRAY_START token
- **THEN** all nested tokens up to and including the matching end token are consumed
- **AND** the next call to `fun_json_next` returns the token after the skipped subtree

#### Scenario: find_key function signature uses String typedef
- **WHEN** a caller invokes `ErrorResult fun_json_find_key(FunJsonState *state, uint64_t depth, String key, FunJsonToken *token)`
- **THEN** all sibling members are scanned until a KEY token matching `key` at the given depth is found
- **AND** `key` uses the `String` typedef — a null-terminated string literal or key value
- **AND** the function computes `fun_string_length(key)` internally for comparison
- **AND** the returned token via `*token` is the value following that key

### Requirement: Non-Mutating Path Query
The JSON module SHALL provide `fun_json_query` that scans the document without modifying the input buffer, returning a token via output parameter.

#### Scenario: Query function signature uses String typedefs
- **WHEN** a caller invokes `ErrorResult fun_json_query(String data, uint64_t len, String path, FunJsonToken *token)`
- **THEN** `data` uses the `String` typedef and is NOT modified (const)
- **AND** `path` uses the `String` typedef
- **AND** `*token` is populated with type, value (String), and length into the original data
- **AND** `token.value` is NOT null-terminated (caller must use `token.length` or `fun_json_token_copy_string`)

#### Scenario: Query finds string value
- **WHEN** `fun_json_query(data, len, "apps.http.servers.restic.routes.0.handle.1.handler", &token)` is called on the caddy config
- **THEN** a STRING token with `value="restic"` and `length=6` is returned

#### Scenario: Query finds array
- **WHEN** `fun_json_query(data, len, "apps.http.servers.restic.routes", &token)` is called
- **THEN** an ARRAY_START token at the correct depth is returned

#### Scenario: Query path not found
- **WHEN** `fun_json_query(data, len, "nonexistent.key", &token)` is called
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned

#### Scenario: Query stops early
- **WHEN** `fun_json_query` finds a match before reaching end of document
- **THEN** scanning stops at the matched token
- **AND** tokens after the match are not parsed

#### Scenario: Multiple queries are idempotent
- **WHEN** `fun_json_query` is called twice on the same `data` with different paths
- **THEN** both calls succeed
- **AND** the buffer is unmodified after both calls
- **AND** returned value pointers remain valid

### Requirement: Typed Value Extractors
The JSON module SHALL provide functions to extract typed values from any token without additional allocation. Extractor return types follow the config module pattern.

#### Scenario: extractor signatures
- **WHEN** calling `int64Result fun_json_token_as_int(FunJsonToken *token)` on NUMBER "42"
- **THEN** result is `int64_t` 42
- **AND** calling with null token returns `ERROR_CODE_NULL_POINTER`
- **AND** calling with STRING token returns `ERROR_CODE_JSON_TYPE_MISMATCH` (279)

#### Scenario: Extract double from number token
- **WHEN** `doubleResult fun_json_token_as_double(FunJsonToken *token)` is called on NUMBER "3.14"
- **THEN** the result is `double` 3.14

#### Scenario: Extract bool from bool token
- **WHEN** `boolResult fun_json_token_as_bool(FunJsonToken *token)` is called on BOOL true
- **THEN** the result is `true`

#### Scenario: Check null token
- **WHEN** `boolResult fun_json_token_is_null(FunJsonToken *token)` is called on NULL token
- **THEN** the result is `true`
- **AND** calling on STRING token returns `false` (not an error)

#### Scenario: Copy string from token uses OutputString
- **WHEN** `ErrorResult fun_json_token_copy_string(FunJsonToken *token, OutputString out, uint64_t out_size)` is called on STRING or KEY token
- **THEN** `out` uses the `OutputString` typedef and receives the null-terminated value
- **AND** if `out_size` is too small, `ERROR_CODE_BUFFER_TOO_SMALL` is returned
- **AND** works for both query tokens (non-null-terminated source) and tokenizer tokens (null-terminated source)

### Requirement: Convenience Query-Extract Combinators
The JSON module SHALL provide single-call functions that combine non-mutating query with typed extraction.

#### Scenario: Convenience signatures use String and OutputString
- **WHEN** calling `ErrorResult fun_json_query_string(String data, uint64_t len, String path, OutputString out, uint64_t out_size)`
- **THEN** `data` and `path` use `String` typedef, `out` uses `OutputString` typedef
- **AND** data is NOT modified
- **AND** `out` receives the null-terminated value at path
- **AND** the call is idempotent (repeatable on same data)

#### Scenario: Query int in one call
- **WHEN** `int64Result fun_json_query_int(String data, uint64_t len, String path)` is called on `{"port":8080}`
- **THEN** the result is `int64_t` 8080

#### Scenario: Query double in one call
- **WHEN** `doubleResult fun_json_query_double(String data, uint64_t len, String path)` is called on `{"pi":3.14}`
- **THEN** the result is `double` 3.14

#### Scenario: Query bool in one call
- **WHEN** `boolResult fun_json_query_bool(String data, uint64_t len, String path)` is called on `{"enabled":true}`
- **THEN** the result is `true`

#### Scenario: Query convenience type mismatch
- **WHEN** `fun_json_query_string(data, len, "routes", out, size)` is called and the target is an ARRAY_START
- **THEN** an error result with code `ERROR_CODE_JSON_TYPE_MISMATCH` (279) is returned

### Requirement: Typed Array Extractors
The JSON module SHALL provide single-call functions that copy JSON arrays of numbers into caller-allocated buffers, returning the element count.

#### Scenario: Double array signature
- **WHEN** calling `uint64Result fun_json_query_double_array(String data, uint64_t len, String path, double *out, uint64_t max_count)`
- **THEN** the non-mutating scan walks the JSON array at `path`
- **AND** each number element is parsed as `double` and written to `out`
- **AND** the returned `value` is the number of elements copied (capped at `max_count`)
- **AND** `uint64Result` uses the pre-defined `uint64_tResult` type from `error.h`

#### Scenario: Int array signature
- **WHEN** calling `uint64Result fun_json_query_int_array(String data, uint64_t len, String path, int64_t *out, uint64_t max_count)`
- **THEN** each number element is parsed as `int64_t` and written to `out`

#### Scenario: Copy glTF VEC3 vector
- **WHEN** `fun_json_query_double_array(data, len, "accessors.1.max", out, 4)` is called on `"max": [1.0, 1.0, 0.0]`
- **THEN** the result value is `uint64_t` 3
- **AND** `out = [1.0, 1.0, 0.0]`

#### Scenario: Copy index array
- **WHEN** `fun_json_query_int_array(data, len, "scenes.0.nodes", out, 16)` is called on `"nodes": [0]`
- **THEN** the result value is `uint64_t` 1
- **AND** `out[0] = 0`

#### Scenario: Target is not an array
- **WHEN** `fun_json_query_int_array(data, len, "scene", out, 16)` is called and "scene" is a NUMBER
- **THEN** an error result with code `ERROR_CODE_JSON_TYPE_MISMATCH` (279) is returned

#### Scenario: Array contains non-numeric element
- **WHEN** `fun_json_query_int_array` encounters a STRING or OBJECT element inside the array
- **THEN** an error result with code `ERROR_CODE_JSON_TYPE_MISMATCH` (279) is returned

#### Scenario: Path not found
- **WHEN** `fun_json_query_double_array(data, len, "nonexistent", out, 4)` is called
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned

#### Scenario: Buffer larger than array
- **WHEN** `fun_json_query_int_array(data, len, path, out, 100)` is called on an array of 5 elements
- **THEN** the result value is `uint64_t` 5
- **AND** elements 0-4 of `out` are populated

#### Scenario: Idempotent — no buffer mutation
- **WHEN** `fun_json_query_int_array` is called twice on the same `data` with the same path
- **THEN** both calls succeed with the same count and values
- **AND** the data buffer is unmodified

### Requirement: String Array Extractor
The JSON module SHALL provide a function that copies a JSON array of strings into a caller-allocated buffer, returning the element count.

#### Scenario: String array signature
- **WHEN** calling `uint64Result fun_json_query_string_array(String data, uint64_t len, String path, OutputString buffer, uint64_t buffer_size)`
- **THEN** the non-mutating scan walks the JSON array at `path`
- **AND** each string value is copied into `buffer`, null-terminated, sequentially
- **AND** the returned `value` is the number of strings copied

#### Scenario: Copy host list
- **WHEN** `fun_json_query_string_array(data, len, "hosts", buf, 256)` is called on `"hosts": ["a.example.com", "b.example.com"]`
- **THEN** the result value is `uint64_t` 2
- **AND** `buf` contains `"a.example.com\0b.example.com\0"`
- **AND** caller can walk with `p = buf; p += fun_string_length(p) + 1`

#### Scenario: Empty string array
- **WHEN** `fun_json_query_string_array(data, len, "tags", buf, 256)` is called on `"tags": []`
- **THEN** the result value is `uint64_t` 0
- **AND** buffer is unmodified

#### Scenario: Target is not an array
- **WHEN** `fun_json_query_string_array(data, len, "scene", buf, 256)` is called and "scene" is a NUMBER
- **THEN** an error result with code `ERROR_CODE_JSON_TYPE_MISMATCH` (279) is returned

#### Scenario: Path not found
- **WHEN** `fun_json_query_string_array(data, len, "nonexistent", buf, 256)` is called
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned

#### Scenario: Buffer overflow
- **WHEN** `fun_json_query_string_array` is called with a buffer smaller than the total string content
- **THEN** as many complete strings as fit are copied
- **AND** strings are never truncated mid-value

#### Scenario: Idempotent
- **WHEN** `fun_json_query_string_array` is called twice on the same `data`
- **THEN** both calls succeed with the same count and content
- **AND** the data buffer is unmodified

### Requirement: In-Place Buffer Mutation (Tokenizer Only)
The JSON module SHALL modify the input buffer during tokenization, and query functions SHALL NOT.

#### Scenario: Value pointers valid after tokenization
- **WHEN** tokenizer iteration completes successfully
- **THEN** all `token.value` pointers (String) point to null-terminated substrings within the original buffer
- **AND** these pointers remain valid as long as the original buffer is not freed or overwritten

#### Scenario: Query does not mutate
- **WHEN** `fun_json_query` or `fun_json_query_string` is called on `String data`
- **THEN** the data buffer is NOT modified (const-qualified at the type level)
- **AND** repeated calls on the same data are safe and produce correct results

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
