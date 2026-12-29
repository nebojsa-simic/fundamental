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
The JSON module SHALL initialise a streaming tokenizer over a caller-provided `char *` buffer. The pointer type is retained for API compatibility; initialisation, tokenization, query and validation never modify input bytes, and only `fun_json_compact` moves bytes inside a streaming window.

#### Scenario: Successful initialisation
- **WHEN** `ErrorResult fun_json_init(FunJsonState *state, char *data, uint64_t len)` is called with a non-null state, non-null buffer, and valid length
- **THEN** the tokenizer is ready to yield tokens from the buffer
- **AND** the input buffer is NOT modified by initialisation, tokenization or validation (only an explicit `fun_json_compact` call moves bytes in a streaming window)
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
- **AND** value pointers point into the unmodified input buffer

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
- **THEN** a STRING token is yielded with `value` pointing at the 11 raw bytes `hello world` and `length=11`
- **AND** `token.value` is not NUL-terminated; callers use `token.length` or decoded extraction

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
STRING and KEY tokens SHALL expose `value`/`length` as the raw byte span between the quotes with escapes intact and not NUL-terminated. `fun_json_token_copy_string` and `fun_json_query_string` SHALL decode JSON escapes to UTF-8 with `out_size` including the terminating NUL; too-small buffers return `ERROR_CODE_BUFFER_TOO_SMALL` without writes. `\u0000` decodes to an embedded NUL before the terminator. `fun_json_query_string_array` follows String Array Extractor.

#### Scenario: Escaped quote
- **WHEN** parsing `"he\"llo"`
- **THEN** the STRING token has `length=7` and its 7 raw bytes are `he\"llo`
- **AND** the escape sequence is not compacted

#### Scenario: Escaped backslash
- **WHEN** parsing `"a\\b"`
- **THEN** the STRING token has `length=4` and its raw bytes are `a\\b`

#### Scenario: Escaped newline
- **WHEN** parsing `"line\nbreak"`
- **THEN** the STRING token has `length=11` and its raw bytes contain the two characters backslash and `n`, not byte 0x0A

#### Scenario: Escaped tab
- **WHEN** parsing `"col1\tcol2"`
- **THEN** the STRING token has `length=10` and its raw bytes contain the two characters backslash and `t`, not byte 0x09

#### Scenario: Unicode escape
- **WHEN** parsing `"\u0041"`
- **THEN** the STRING token has `length=6` and its raw bytes are `\u0041`

#### Scenario: Decoded escaped quote
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"he\"llo"`
- **THEN** `out` contains `he"llo` with a terminating NUL

#### Scenario: Decoded escaped backslash
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"a\\b"`
- **THEN** `out` contains `a\b` with a terminating NUL

#### Scenario: Decoded escaped newline and tab
- **WHEN** `fun_json_token_copy_string` is called on STRING tokens for `"line\nbreak"` and `"col1\tcol2"`
- **THEN** `out` contains a literal newline byte 0x0A and a literal tab byte 0x09 respectively

#### Scenario: Decoded unicode escape
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"\u0041"`
- **THEN** `out` contains `A` with a terminating NUL

#### Scenario: Decoded mixed escapes
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"v1.0\"rc\"\u002d1"`
- **THEN** `out` contains `v1.0"rc"-1` with a terminating NUL

#### Scenario: Decoded surrogate pair
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"\uD83D\uDE00"`
- **THEN** `out` contains the 4 UTF-8 bytes `F0 9F 98 80` and a terminating NUL

#### Scenario: Decoded raw multi-byte UTF-8
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"héllo"` (raw bytes `68 C3 A9 6C 6C 6F`, length 6)
- **THEN** `out` contains the same bytes `68 C3 A9 6C 6C 6F` and a terminating NUL

#### Scenario: Decoded slash and control escapes
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"\/\b\f\r"`
- **THEN** `out` contains bytes `/`, `0x08`, `0x0C` and `0x0D` and a terminating NUL

#### Scenario: Decoded buffer exact fit and too small
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"\u0041"` (raw length 6, decoded length 1)
- **THEN** `out_size == 2` succeeds and writes bytes `41 00`
- **AND** `out_size == 1` returns `ERROR_CODE_BUFFER_TOO_SMALL` and leaves `out` unmodified

#### Scenario: Decoded surrogate pair buffer fit
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"\uD83D\uDE00"` (raw length 12, decoded length 4)
- **THEN** `out_size == 5` succeeds and writes bytes `F0 9F 98 80 00`
- **AND** `out_size == 4` returns `ERROR_CODE_BUFFER_TOO_SMALL` and leaves `out` unmodified

#### Scenario: Embedded NUL from unicode escape
- **WHEN** `fun_json_token_copy_string` is called on the STRING token for `"a\u0000b"`
- **THEN** the decoded length is 3 and `out` contains bytes `61 00 62 00`
- **AND** with `out_size == 3` it returns `ERROR_CODE_BUFFER_TOO_SMALL` and leaves `out` unmodified

#### Scenario: Query string decodes escapes
- **WHEN** `fun_json_query_string` is called on `{"tag":"v1.0\"rc\"\u002d1"}` at path `tag`
- **THEN** `out` contains `v1.0"rc"-1` with a terminating NUL
- **AND** `out_size` is checked against the decoded length plus one with no partial write on `ERROR_CODE_BUFFER_TOO_SMALL`

### Requirement: JSON Error Detection
The JSON module SHALL detect and report malformed JSON with specific error codes on `fun_json_next` in one-shot and streaming parses. Mismatched or illegal closing delimiters and illegal/misplaced colons are `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) before any missing-comma or missing-colon rule. Allowed number/literal token-boundary bytes are JSON whitespace, `,`, `]`, `}`, `:` (or end of non-streaming input).

#### Scenario: Unterminated string
- **WHEN** `fun_json_next` in non-streaming/one-shot mode encounters a string literal with no closing quote before end of buffer and no earlier invalid content
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_UNTERMINATED_STRING` (271) is returned
- **AND** in streaming mode, end of window/input on an unterminated string yields `FUN_JSON_INCOMPLETE`, never `ERROR_CODE_JSON_UNTERMINATED_STRING`

#### Scenario: Invalid number format
- **WHEN** `fun_json_next` encounters a malformed number (e.g., `01`, `1.`, `1e`, `1x`, `1.2.3`, `1{`, `1[` or `1"`)
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_INVALID_NUMBER` (272) is returned

#### Scenario: Unexpected token
- **WHEN** `fun_json_next` encounters a byte that does not start a valid JSON token, a mismatched closing delimiter (`]` in an object or `}` in an array), a leading/duplicate/trailing comma (`[,1]`, `[1,,2]`, `[1,]`, `{"a":1,}`, `{"a":1,,"b":2}`), a misplaced/illegal/duplicate colon (`1:2`, `true:`, `{"a":1:2}`, `{"a"::1}`, `[1::2]`, `[1 ::2]`), or invalid literal/value start (`tru`, `nul`, `truex`, `true{`, `true[`, `true"`, `+1`, `.5`)
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) is returned
- **AND** for root `1:2` and `true:`, the first `fun_json_next` call yields NUMBER `1` / BOOL `true` and this 276 error is returned by the next call (the tokenizer distinction from `fun_json_validate` returning 270 as post-root trailing content)

#### Scenario: Missing colon after key
- **WHEN** `fun_json_next` encounters a key name followed by a non-colon byte before `:` (e.g., `{"a" 1}`, `{"x""v"}` or `{"a"}`)
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_MISSING_COLON` (275) is returned
- **AND** when input ends immediately after the key with no next byte (`{"a"`), `fun_json_next` yields `FUN_JSON_TOKEN_END` with no error instead of `MISSING_COLON` (the validator then reports the unclosed object as `ERROR_CODE_JSON_PARSE_ERROR` (270))

#### Scenario: Missing comma between elements
- **WHEN** `fun_json_next` encounters two values in an array or object without an intervening comma and the next byte is neither a mismatched closing delimiter nor a colon (e.g., `[1 2]` or `{"a":1 "b":2}`)
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_MISSING_COMMA` (277) is returned
- **AND** a mismatched closing delimiter such as `{"a":1]` or `[1}` is classified first as `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276)
- **AND** an illegal colon after a completed value such as `[1 ::2]` or `{"a":1:2}` is classified first as `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276), not 277

#### Scenario: Nesting too deep
- **WHEN** `fun_json_next` encounters nesting exceeding `FUN_JSON_MAX_DEPTH`
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_NESTING_TOO_DEEP` (273) is returned

#### Scenario: General parse error
- **WHEN** `fun_json_next` encounters any other structural violation of the JSON grammar
- **THEN** an `ErrorResult` with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Strict structural errors agree one-shot and chunked
- **WHEN** `{"a":1]`, `[1}`, `[,1]`, `[1,,2]`, `[1,]`, `{"a":1,}`, `{"a":1,,"b":2}`, `{"a"::1}`, `{"a" 1}`, `{"x""v"}`, `[1 2]`, `{"a":1 "b":2}`, `1:2`, `true:`, `{"a":1:2}`, `[1::2]` or `[1 ::2]` is parsed one-shot and in chunks
- **THEN** the one-shot and chunked parses return the same token sequence and error code for each document
- **AND** mismatched closers, leading/duplicate/trailing commas and misplaced/illegal/duplicate colon return 276, missing comma returns 277, and missing colon returns 275

#### Scenario: Number and literal follow bytes
- **WHEN** `fun_json_next` parses `1` followed by whitespace, `,`, `]`, `}` or `:` (and similarly `true`, `false`, `null`)
- **THEN** the token completes and the following delimiter or colon is handled by the next call
- **AND** an attached byte outside that set (`1x`, `1{`, `1[`, `1"` for numbers; `truex`, `true{`, `true[`, `true"` for literals) returns 272 for numbers and 276 for literals
- **AND** one-shot `1x` and `truex` return 272 and 276 respectively on the first `fun_json_next` call with no NUMBER or BOOL token yielded

#### Scenario: Colon boundary and illegal colon precedence
- **WHEN** `1:2`, `true:`, `{"a":1:2}`, `{"a"::1}`, `[1::2]` or `[1 ::2]` is tokenized one-shot and in chunks with `fun_json_next`
- **THEN** a number or literal before `:` completes at the colon boundary (e.g. `1` in `[1::2]` and root `1:2` yield NUMBER `1` first; root `true:` yields BOOL `true` first)
- **AND** the next `fun_json_next` call then rejects the illegal colon position with `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276), never `ERROR_CODE_JSON_INVALID_NUMBER` (272) or `ERROR_CODE_JSON_MISSING_COMMA` (277)
- **AND** `{"a"::1}` and `[1::2]` both return 276; this tokenizer rule does not change `fun_json_validate`, whose post-root trailing-content check returns 270 for root `1:2`/`true:`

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
The JSON module SHALL provide `fun_json_query` that validates the entire document first without modifying the input buffer, then scans the path returning a token via output parameter. A malformed document anywhere (before or after the path) SHALL return the validation error instead of a token.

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
- **WHEN** `fun_json_query(data, len, "nonexistent.key", &token)` is called on a valid document
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned

#### Scenario: Query stops early
- **WHEN** `fun_json_query` is called on a document whose match precedes the end of the document
- **THEN** whole-document validation runs first over the entire input
- **AND** the subsequent path scan still stops at the matched token; tokens after the match are not scanned by the path scan
- **AND** if the suffix is malformed, the validation pass returns the validation error instead of a token: `{"a":1,"b":}` returns `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) and `{"a":1} trailing` returns `ERROR_CODE_JSON_PARSE_ERROR` (270)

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
- **THEN** `out` receives the decoded, null-terminated value of the raw token span
- **AND** `out_size` includes the terminating NUL; if `decoded_len + 1 > out_size`, `ERROR_CODE_BUFFER_TOO_SMALL` is returned and `out` is not modified
- **AND** works for both query tokens and tokenizer tokens, whose raw spans are not NUL-terminated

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
The JSON module SHALL provide a function that copies a JSON array of decoded strings into a caller-allocated buffer, returning the element count. Each decoded string is NUL-terminated; capacity is checked against decoded length plus one. Iteration stops at the first element that does not fit, copying no later or partial element; overflow returns no error and the count copied so far. Embedded `\u0000` NULs are preserved.

#### Scenario: String array signature
- **WHEN** calling `uint64Result fun_json_query_string_array(String data, uint64_t len, String path, OutputString buffer, uint64_t buffer_size)`
- **THEN** the non-mutating scan walks the JSON array at `path`
- **AND** each decoded string value is copied into `buffer`, null-terminated, sequentially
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
- **WHEN** `fun_json_query_string_array` is called with a buffer smaller than the total decoded string content
- **THEN** iteration stops at the first element that does not fit and no later element is copied
- **AND** strings are never truncated mid-value and the partially fitting element is not written
- **AND** the returned error is `NO_ERROR` (never `ERROR_CODE_BUFFER_TOO_SMALL`) and the returned value is the count copied so far

#### Scenario: Escaped elements decode
- **WHEN** `fun_json_query_string_array` is called on `{"hosts":["a\nb","\u0041"]}` at `hosts`
- **THEN** the result value is `uint64_t` 2
- **AND** `buf` contains bytes `61 0A 62 00 41 00`

#### Scenario: Embedded NUL in array element
- **WHEN** `fun_json_query_string_array` is called on `{"hosts":["a\u0000b","c"]}` at `hosts` with a 256-byte buffer
- **THEN** the result value is `uint64_t` 2
- **AND** `buf` contains bytes `61 00 62 00 63 00`
- **AND** a walk using `fun_string_length(p) + 1` cannot distinguish the embedded NUL from an element boundary

#### Scenario: Decoded length determines fit
- **WHEN** `fun_json_query_string_array` is called on `{"hosts":["ab","cd"]}` with a 3-byte buffer
- **THEN** the result value is `uint64_t` 1
- **AND** `buf` contains `ab\0` and `cd` is not written

#### Scenario: Stop at first non-fitting element
- **WHEN** `fun_json_query_string_array` is called on `{"hosts":["abcdef","x"]}` at `hosts` with a 4-byte buffer
- **THEN** the result value is `uint64_t` 0 and the error is `NO_ERROR`
- **AND** `buf` is unmodified: `x` would fit alone but is not copied because iteration stopped at the first non-fitting element

#### Scenario: Idempotent
- **WHEN** `fun_json_query_string_array` is called twice on the same `data`
- **THEN** both calls succeed with the same count and content
- **AND** the data buffer is unmodified

### Requirement: In-Place Buffer Mutation (Tokenizer Only)
The JSON module SHALL NOT modify the input buffer during initialisation, tokenization, querying or validation. The buffer is typed `char *` only so `fun_json_compact` can move bytes inside a streaming window; every other operation is read-only. STRING and KEY token values are raw spans (`value` + `length`) into the buffer and are not NUL-terminated.

#### Scenario: Value pointers valid after tokenization
- **WHEN** tokenizer iteration completes successfully
- **THEN** all `token.value` pointers (String) point to raw spans within the unmodified original buffer
- **AND** each span is exactly `token.length` bytes long and is not NUL-terminated
- **AND** these pointers remain valid as long as the original buffer is not freed, overwritten or (for streaming) compacted

#### Scenario: Query does not mutate
- **WHEN** `fun_json_query` or `fun_json_query_string` is called on `String data`
- **THEN** the data buffer is NOT modified (const-qualified at the type level)
- **AND** repeated calls on the same data are safe and produce correct results

#### Scenario: Validation and tokenization do not mutate
- **WHEN** `fun_json_validate` or one-shot tokenization is called on a document buffer
- **THEN** every input byte is unchanged after the call
- **AND** repeated calls produce the same result

### Requirement: Streaming Feed Contract

In streaming mode the tokenizer SHALL resume from the unconsumed bytes of the caller's buffer when `fun_json_feed` extends the available length, and the yielded token sequence MUST be independent of where chunk boundaries fall. A number or literal at a window end yields `FUN_JSON_INCOMPLETE` until a following byte proves the token ended; non-streaming end of input proves the end.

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

- **WHEN** a document is a bare root scalar such as `42`, `true`, `false` or `null` and its last byte is the final byte of the fed window
- **THEN** `fun_json_next` yields `FUN_JSON_INCOMPLETE` even though the token text is complete
- **AND** the scalar completes only after a byte from the allowed token-boundary set (` `, `\t`, `\n`, `\r`, `,`, `]`, `}`, `:`) follows it in the window
- **AND** a caller whose input is a file containing only `42` or only `true` never observes completion and must report the document incomplete at end of input

#### Scenario: Window exhausted after the final chunk

- **WHEN** every chunk of a balanced document has been fed and all of its tokens consumed
- **THEN** the next `fun_json_next` yields `FUN_JSON_TOKEN_END` with no error
- **AND** a streaming caller tells "window drained" from "document finished" only by knowing whether its own input is exhausted; no additional signal is introduced

#### Scenario: Input exhausted with a pending token

- **WHEN** the caller's input is exhausted while a token is still pending and no further bytes are fed
- **THEN** `fun_json_next` keeps yielding `FUN_JSON_INCOMPLETE` with no error
- **AND** truncation detection is the caller's responsibility, from its own end of input plus a non-empty retained window
- **AND** a streaming parse never reports `ERROR_CODE_JSON_UNTERMINATED_STRING`

#### Scenario: Literal at the end of a window

- **WHEN** `true`, `false` or `null` is fed with its last character at the final byte of a streaming window
- **THEN** `fun_json_next` yields `FUN_JSON_INCOMPLETE` with no error and rollback intact
- **AND** after a following byte from the allowed set is fed (whitespace, `,`, `]`, `}` or `:`), the literal is yielded once with its completed type
- **AND** in non-streaming mode, end of input after the literal completes the token

#### Scenario: Literal and number suffix split across chunks

- **WHEN** `truex` is fed as window `true` followed by `x`, and `[1x]` or `[truex]` is fed in chunks with a boundary between the number/literal and the suffix byte
- **THEN** the first window yields `FUN_JSON_INCOMPLETE` for the pending number/literal
- **AND** after the suffix byte is fed, `truex` and `[truex]` return `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) and `[1x]` returns `ERROR_CODE_JSON_INVALID_NUMBER` (272), with no BOOL/NUMBER token emitted
- **AND** each malformed document reports the same error as the one-shot parse regardless of chunk size or boundary placement

### Requirement: Pending Token Rollback

Before returning `FUN_JSON_INCOMPLETE`, the tokenizer MUST restore the seven values held at call entry — `_pos`, `_in_array[d]`, `_expecting_key[d]`, `_expecting_value[d]`, `_expecting_comma[d]`, `_after_comma[d]`, `_array_index[d]` — set the pending marker, and record the resume offset as the rolled-back cursor, at or before the incomplete token's first byte. A successful resume clears the marker and resets that offset, so a later `_pos == _len` call yields `FUN_JSON_TOKEN_END`.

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

#### Scenario: After-comma state survives chunked re-parse

- **WHEN** a document with a trailing comma after an object or array value, such as `{"a":1,"b":2,}` or `[1,2,]`, is parsed one-shot and in chunks whose boundary falls inside the last value
- **THEN** rollback restores `_after_comma[d]` along with the other per-depth state
- **AND** both parses reject the trailing closer with `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) identically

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

`fun_json_init` and every internally created state MUST initialize the pending marker and offset, streaming flag and every per-depth flag they read. Container entry points MUST initialize all per-depth flags (including after-comma) and `_array_index[dc]` before use: object tokens report `array_index == 0`, array elements keep their real index, and no flag or index is read uninitialized. `ERROR_CODE_JSON_UNTERMINATED_STRING` is non-streaming only; streaming reports `FUN_JSON_INCOMPLETE` at EOF.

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

### Requirement: Whole-Document JSON Validation
The JSON module SHALL provide `ErrorResult fun_json_validate(String data, uint64_t len)` as a bounded, non-mutating, no-heap check of a complete JSON document. Exactly one root value is required, surrounded only by optional JSON whitespace; empty or whitespace-only input, unclosed containers, mismatched delimiters and trailing content are rejected. Existing JSON error codes are reused; null data returns `ERROR_CODE_NULL_POINTER` (checked before length).

#### Scenario: Valid document accepted
- **WHEN** `fun_json_validate` is called on `{"a":[1,true,null,"x"]}` with optional leading and trailing whitespace
- **THEN** it returns no error
- **AND** a repeated call on the same input also returns no error

#### Scenario: Valid scalar roots accepted
- **WHEN** `fun_json_validate` is called on `42`, `"x"`, `true`, `false` or `null` with optional surrounding whitespace
- **THEN** each returns no error

#### Scenario: Null data
- **WHEN** `fun_json_validate` is called with a null data pointer and `len == 0` or `len > 0`
- **THEN** an error result with code `ERROR_CODE_NULL_POINTER` is returned (checked before length)

#### Scenario: Empty or whitespace-only input
- **WHEN** `fun_json_validate` is called with non-null data and `len == 0`, or with non-null data containing only space, tab, newline and carriage-return bytes
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Trailing content rejected
- **WHEN** `fun_json_validate` is called on `1 2`, `{} []`, `1]`, `1:2` or `true:` (any non-whitespace byte after a complete root value)
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Unclosed container rejected
- **WHEN** `fun_json_validate` is called on `{"a":1`, `[1,2` or `{"a"` (end of input after a key with no next byte)
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Length bounds the input
- **WHEN** `fun_json_validate` is called with `"42junk"` and `len == 2`, or with `"\"x\"garbage"` and `len == 3`
- **THEN** it returns no error and never reads a byte past `len`

#### Scenario: Mismatched delimiters rejected
- **WHEN** `fun_json_validate` is called on `{"a":1]` or `[1}`
- **THEN** an error result with code `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) is returned

#### Scenario: Leading, duplicate and trailing commas rejected
- **WHEN** `fun_json_validate` is called on `[,1]`, `[1,,2]`, `[1,]`, `{"a":1,}` or `{"a":1,,"b":2}`
- **THEN** an error result with code `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) is returned

#### Scenario: Missing comma rejected
- **WHEN** `fun_json_validate` is called on `[1 2]` or `{"a":1 "b":2}`
- **THEN** an error result with code `ERROR_CODE_JSON_MISSING_COMMA` (277) is returned

#### Scenario: Missing colon rejected
- **WHEN** `fun_json_validate` is called on `{"a" 1}` or `{"x""v"}`
- **THEN** an error result with code `ERROR_CODE_JSON_MISSING_COLON` (275) is returned

#### Scenario: Illegal or duplicate colon rejected
- **WHEN** `fun_json_validate` is called on `{"a":1:2}`, `{"a"::1}`, `[1::2]` or `[1 ::2]` (colon violations inside containers)
- **THEN** an error result with code `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) is returned

#### Scenario: Invalid number rejected
- **WHEN** `fun_json_validate` is called on `01`, `1.`, `1e`, `-`, `1x`, `1.2.3`, `1{`, `1[` or `1"`
- **THEN** an error result with code `ERROR_CODE_JSON_INVALID_NUMBER` (272) is returned

#### Scenario: Invalid literal or value start rejected
- **WHEN** `fun_json_validate` is called on `tru`, `nul`, `truex`, `falsehood`, `true{`, `true[`, `true"`, `+1` or `.5`
- **THEN** an error result with code `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) is returned

#### Scenario: Malformed string content rejected
- **WHEN** `fun_json_validate` is called on `{"a":"\q"}` (invalid escape), a document whose string contains a raw control byte below 0x20, or a string containing invalid UTF-8 (e.g. raw byte 0xFF)
- **THEN** each returns an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270)

#### Scenario: Unterminated string with valid prefix rejected
- **WHEN** `fun_json_validate` is called on `"abc` with no closing quote (non-streaming input, valid prefix)
- **THEN** an error result with code `ERROR_CODE_JSON_UNTERMINATED_STRING` (271) is returned

#### Scenario: Nesting limit enforced
- **WHEN** `fun_json_validate` is called on 33 or more nested `[` or `{` containers
- **THEN** an error result with code `ERROR_CODE_JSON_NESTING_TOO_DEEP` (273) is returned
- **AND** exactly `FUN_JSON_MAX_DEPTH` nested arrays and exactly `FUN_JSON_MAX_DEPTH` nested objects, with their closers, return no error

#### Scenario: Validation does not modify input
- **WHEN** `fun_json_validate` is called on a valid or malformed document buffer
- **THEN** every input byte is unchanged after the call

### Requirement: Strict JSON String Validation
STRING and KEY tokens SHALL be strictly validated in one-shot and streaming tokenization. Raw control bytes below 0x20, invalid UTF-8, escapes other than `\" \\ \/ \b \f \n \r \t \uXXXX`, `\u` escapes with a present non-hex byte before four hex digits, and lone or unpaired surrogates are rejected. A token merely truncated at a streaming window end yields `FUN_JSON_INCOMPLETE`; wholly present invalid content returns an error immediately.

#### Scenario: Allowed escapes accepted
- **WHEN** parsing `"a\"b\\c\/d\b\f\n\r\t\u0041"`
- **THEN** tokenization succeeds without error

#### Scenario: Invalid escape rejected
- **WHEN** parsing `"a\qb"` or `"a\xb"`
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Non-hex unicode escape rejected
- **WHEN** parsing `"\u12G4"` or `"\u12\"4"`
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Truncated unicode escape rejected
- **WHEN** parsing `"\u12` with no closing quote in non-streaming mode
- **THEN** an error result with code `ERROR_CODE_JSON_UNTERMINATED_STRING` (271) is returned
- **AND** `"\u12"` returns `ERROR_CODE_JSON_PARSE_ERROR` (270) because the quote is a non-hex digit before four hex digits were read

#### Scenario: Invalid byte in unterminated string wins
- **WHEN** non-streaming input is an unterminated string containing a raw NUL/control byte before input end (e.g. `{"a":[1,"x` followed by byte 0x00 within `len`)
- **THEN** `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned instead of `ERROR_CODE_JSON_UNTERMINATED_STRING` (271), because the raw control byte is the first violation in byte order

#### Scenario: Lone surrogate rejected
- **WHEN** parsing `"\uD800"` or `"\uDC00"`
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Unpaired high surrogate rejected
- **WHEN** parsing `"\uD800\u0041"` or `"\uD800x"`
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Surrogate pair accepted
- **WHEN** parsing `"\uD83D\uDE00"`
- **THEN** tokenization succeeds with `length=12`
- **AND** decoding is covered by `Decoded surrogate pair` in JSON String Escape Handling

#### Scenario: Raw control bytes rejected
- **WHEN** parsing a string containing raw byte 0x09, 0x0A or 0x01 between the quotes
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Valid UTF-8 accepted
- **WHEN** parsing strings containing UTF-8 `héllo`, `€` and `😀`
- **THEN** tokenization succeeds and `length` equals the raw UTF-8 byte count
- **AND** decoded extraction is covered by `Decoded raw multi-byte UTF-8` in JSON String Escape Handling

#### Scenario: Invalid UTF-8 rejected
- **WHEN** parsing strings containing stray continuation byte 0x80, lead byte 0xFF, overlong `C0 AF`, UTF-8 surrogate `ED A0 80`, above U+10FFFF `F4 90 80 80` or truncated `C3` before the closing quote
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Keys are strictly validated
- **WHEN** parsing an object whose KEY contains invalid escape `\q`, a raw control byte below 0x20 or invalid UTF-8
- **THEN** an error result with code `ERROR_CODE_JSON_PARSE_ERROR` (270) is returned

#### Scenario: Streaming truncated token yields incomplete
- **WHEN** a streaming window ends inside an escape, a `\uXXXX` sequence, a surrogate pair or a multi-byte UTF-8 sequence in a STRING or KEY
- **THEN** `fun_json_next` returns `FUN_JSON_INCOMPLETE` with no error and rollback intact
- **AND** after `fun_json_feed` supplies the remaining bytes the token is yielded once with the same type, raw value and length as the one-shot parse

#### Scenario: Streaming invalid content errors immediately
- **WHEN** a streaming window contains wholly present invalid string content such as `"a\q"`, a raw control byte or `"\u12G4"`
- **THEN** `fun_json_next` returns `ERROR_CODE_JSON_PARSE_ERROR` (270) without waiting for further input
- **AND** a fully fed malformed document reports the same error code as the one-shot parse

### Requirement: Full-Document Validation of Query Entry Points
`fun_json_query`, every `fun_json_query_*` convenience and array extractor, and `fun_json_for_each` SHALL validate the whole document before producing a result. A malformed document anywhere, including after a matched path or when the path does not exist, SHALL fail with the document validation error rather than `ERROR_CODE_JSON_PATH_NOT_FOUND` or a partial result.

#### Scenario: Convenience queries reject malformed documents after the path
- **WHEN** `fun_json_query_string`, `fun_json_query_int`, `fun_json_query_double` or `fun_json_query_bool` is called with a valid value at the path followed by malformed content, for example `{"n":1} trailing`
- **THEN** each returns `ERROR_CODE_JSON_PARSE_ERROR` (270)
- **AND** no extracted value is reported as success

#### Scenario: Array extractors reject malformed documents after the matched array
- **WHEN** `fun_json_query_int_array`, `fun_json_query_double_array` or `fun_json_query_string_array` is called on `{"a":[1],"bad":}` at path `a`
- **THEN** each returns `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276)
- **AND** a document with trailing content after the array returns `ERROR_CODE_JSON_PARSE_ERROR` (270)

#### Scenario: for_each validates before invoking the callback
- **WHEN** `fun_json_for_each` is called on `{"items":[1],"bad":}` at path `items`
- **THEN** it returns `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276)
- **AND** the callback is not invoked

#### Scenario: Validation error takes precedence over path not found
- **WHEN** `fun_json_query` is called on a malformed document such as `{"a":1,}` with path `missing`
- **THEN** it returns `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) instead of `ERROR_CODE_JSON_PATH_NOT_FOUND` (278)

#### Scenario: Malformed content before the path is rejected
- **WHEN** `fun_json_query` is called on `{"bad":"\q","a":1}` at path `a`
- **THEN** it returns `ERROR_CODE_JSON_PARSE_ERROR` (270)

### Requirement: Decoded JSON Key Matching
The JSON module SHALL match KEY tokens by decoded UTF-8 string value in `fun_json_find_key`, `fun_json_query` path segments and `fun_json_init_at_path` path segments, so a key such as `"a\u0062"` matches `ab`. Path strings are plain NUL-terminated UTF-8 and not JSON-escaped; a path segment cannot express an embedded NUL, so a key like `"a\u0000b"` never matches any path segment.

#### Scenario: find_key matches an escaped key
- **WHEN** `fun_json_find_key` scans `{"a\u0062":42}` at depth 1 with key `ab`
- **THEN** it succeeds and returns the NUMBER token `42`

#### Scenario: Query matches an escaped key
- **WHEN** `fun_json_query` is called on `{"a\u0062":42}` with path `ab`
- **THEN** it returns the NUMBER token `42` with `length=2`

#### Scenario: Nested escaped key matches
- **WHEN** `fun_json_query` is called on `{"outer":{"a\u0062":"v"}}` with path `outer.ab`
- **THEN** it returns a STRING token with `value="v"` and `length=1`

#### Scenario: Path segments are not JSON-escaped
- **WHEN** `fun_json_query` is called on `{"ab":1}` with path `a\u0062`
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned

#### Scenario: Non-matching escaped key
- **WHEN** `fun_json_query` is called on `{"a\u0062":1}` with path `ac`
- **THEN** an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278) is returned

#### Scenario: init_at_path matches an escaped key
- **WHEN** `fun_json_init_at_path` is called on `{"a\u0062":{"x":1}}` with path `ab`
- **THEN** it succeeds, sets `*base_depth`, and the next `fun_json_next` yields `OBJECT_START`

#### Scenario: Embedded-NUL key never matches a path segment
- **WHEN** `fun_json_query` is called on `{"a\u0000b":1}` with path `ab`, `fun_json_find_key` scans the same document with key `ab`, or `fun_json_init_at_path` is called with path `ab`
- **THEN** each returns an error result with code `ERROR_CODE_JSON_PATH_NOT_FOUND` (278)

### Requirement: Decoded Token Value Equality
`fun_json_token_value_equals` SHALL compare the decoded UTF-8 string value for STRING and KEY tokens. For other tokens it SHALL compare the raw token bytes as before. `expected` is NUL-terminated, so a decoded value containing `\u0000` never compares equal.

#### Scenario: Escaped STRING equals decoded expected
- **WHEN** `fun_json_token_value_equals` is called on a token for `"a\u0062"` with expected `ab`
- **THEN** it returns `true`
- **AND** with expected `a\u0062` (literal backslash-u) it returns `false`

#### Scenario: Escaped KEY equals decoded expected
- **WHEN** `fun_json_token_value_equals` is called on a KEY token for `"a\u0062"` with expected `ab`
- **THEN** it returns `true`

#### Scenario: Mixed escaped value equals decoded expected
- **WHEN** `fun_json_token_value_equals` is called on a STRING token for `"v1.0\"rc\"\u002d1"` with expected `v1.0"rc"-1`
- **THEN** it returns `true`

#### Scenario: Number token compares raw bytes
- **WHEN** `fun_json_token_value_equals` is called on a NUMBER token `42` with expected `42`
- **THEN** it returns `true`
- **AND** with expected `43` or a different length it returns `false`

#### Scenario: Embedded NUL cannot equal a NUL-terminated expected
- **WHEN** `fun_json_token_value_equals` is called on a STRING token for `"\u0000"` with expected `""`
- **THEN** it returns `false`

### Requirement: JSON Double Extraction Range and Bounds
`fun_json_token_as_double` SHALL convert JSON number tokens to binary64 in O(len) time, no per-exponent loop: accumulate up to 17 significant digits left to right in binary64 (truncating extras), track scale, saturate exponent relative to scale, and scale by nearest-binary64 powers of ten: scale > 308 -> signed infinity; 0..308 -> multiply by table[scale]; -scale <= 308 -> divide; -scale 309..340 -> two-step divide; -scale > 340 -> signed zero; overflow -> signed infinity; no new error code.

#### Scenario: Large positive exponent yields signed infinity in O(token length)
- **WHEN** `fun_json_token_as_double` is called on NUMBER tokens `1e309`, `-1e309`, `1e200000000` (11 bytes), `1e9999999999999999999999999999999999999` (37 exponent digits) and `1e2000000000` (12 bytes, timed with `fun_timing_now_ns()`)
- **THEN** each returns no error; the positive tokens yield `+infinity` and `-1e309` yields `-infinity`
- **AND** the 37-digit exponent token yields `+infinity` deterministically, exercising the exponent saturation/overflow path (the timing budget independently catches the old linear loop)
- **AND** converting `1e2000000000` returns `+infinity` with elapsed time less than 1000 ms (1,000,000,000 ns) measured with `fun_timing_now_ns()`, independent of the 2,000,000,000 exponent value

#### Scenario: Large negative exponent yields signed zero
- **WHEN** `fun_json_token_as_double` is called on NUMBER tokens `1e-324`, `1e-200000000`, `1e-9999999999999999999999999999999999999` and `-1e-9999999999999999999999999999999999999`, and on `1e-2000000000` (13 bytes, timed with `fun_timing_now_ns()`)
- **THEN** each returns no error and the result is zero
- **AND** `1e-324`, `1e-200000000`, `1e-9999999999999999999999999999999999999` and `1e-2000000000` yield `+0.0` (bits `0x0000000000000000ULL`), and `-1e-9999999999999999999999999999999999999` yields `-0.0`
- **AND** converting `1e-2000000000` returns `+0.0` with elapsed time less than 1000 ms (1,000,000,000 ns) measured with `fun_timing_now_ns()`, covering the negative-exponent branch

#### Scenario: Zero mantissa yields signed zero regardless of exponent
- **WHEN** `fun_json_token_as_double` is called on NUMBER tokens `0e999999999999999999`, `-0e999999999999999999`, `0e-999999999999999999`, `0e309` and `-0`
- **THEN** each returns no error with a zero result (never NaN or infinity)
- **AND** `-0e999999999999999999` and `-0` yield `-0.0`, and the tokens without a leading `-` (`0e999999999999999999`, `0e-999999999999999999`, `0e309`) yield `+0.0`

#### Scenario: In-range boundary and subnormal values are pinned
- **WHEN** `fun_json_token_as_double` is called on NUMBER tokens `1e308`, `1.7976931348623157e308`, `2.2250738585072014e-308`, `1e-308`, `1e-309`, `1e-323` and `5e-324`
- **THEN** each returns no error and yields its exact binary64 value: `1e308` -> `0x1.1ccf385ebc8a0p+1023`, `1.7976931348623157e308` -> `0x1.fffffffffffffp+1023` (finite maximum, not infinity), `2.2250738585072014e-308` -> `0x1p-1022` (smallest positive normal), `1e-308` -> `0x0.730d67819e8d2p-1022` (subnormal), `1e-309` -> `0x0.0b8157268fdafp-1022`, `1e-323` -> `0x0.0000000000002p-1022` and `5e-324` -> `0x0.0000000000001p-1022` (smallest positive subnormal)

#### Scenario: Fractional scaling and precision values are pinned
- **WHEN** `fun_json_token_as_double` is called on NUMBER tokens `3.14`, `0.1`, `0.01`, `12.34`, `1e123`, `1e+123`, `1e-123`, `2E-99`, `-2.5e107`, `0.1e309`, `10e307`, `10e308`, `1e-307`, `99999999999999999`, `1234567890123456789012345` and `0.0000000000000000000000000000000000000000000000001e50`
- **THEN** each returns no error and yields its exact binary64 value: `3.14` -> `0x1.91eb851eb851fp+1`, `0.1` -> `0x1.999999999999ap-4`, `0.01` -> `0x1.47ae147ae147bp-7`, `12.34` -> `0x1.8ae147ae147aep+3`, `1e123` and `1e+123` -> `0x1.83425a5f872f1p+408`, `1e-123` -> `0x1.5275ed8d8f36cp-409`, `2E-99` -> `0x1.17f7d4ed8c33ep-328`, `-2.5e107` -> `-0x1.b403dcc834e12p+356`, `0.1e309` and `10e307` -> `0x1.1ccf385ebc8a0p+1023` (`1e308`), `10e308` -> `+infinity`, `1e-307` -> `0x1.1fa182c40c60ep-1020` (the divide rule, one ulp above nearest binary64), `99999999999999999` -> `0x1.6345785d8a001p+56` (left-to-right binary64 accumulation `mantissa = mantissa * 10.0 + digit`, not a one-shot integer conversion), and the leading-zero fraction -> `0x1.4p+3` (`10.0`)
- **AND** `1234567890123456789012345` keeps only the first 17 significant digits (`12345678901234567`, truncating the remaining 8 digits, not rounding) and yields `0x1.056e0f36a6444p+80` (`1.2345678901234568e24`)

#### Scenario: Long decimal scale cancelled by a large exponent stays exact
- **WHEN** `fun_json_token_as_double` is called on the token `0.` followed by 1,000,001 `0` digits then `1e1000002`, and on the token `1` followed by 1,000,002 `0` digits then `e-1000002`
- **THEN** each returns no error and yields `1.0` (`0x1p+0`)
- **AND** exponent accumulation is exact whenever the exponent magnitude is at most `|scale| + 400`; saturation occurs only above that bound, where the net scale is provably greater than 400 (infinity) or less than -400 (zero)

#### Scenario: Query and array extractors share the bounded conversion
- **WHEN** `fun_json_query_double` is called on `{"x":1e200000000}`, `{"x":-1e-999999999999999999}`, `{"x":0e999999999999999999}`, `{"x":1e2000000000}` and `{"x":1e-2000000000}` (the last two timed with `fun_timing_now_ns()`)
- **THEN** the calls return no error and yield `+infinity`, `-0.0`, `+0.0`, `+infinity` and `+0.0` respectively
- **AND** the `{"x":1e2000000000}` and `{"x":1e-2000000000}` queries each complete in less than 1000 ms (1,000,000,000 ns) measured with `fun_timing_now_ns()`
- **AND** `fun_json_query_double_array` on `{"a":[1e400,-1e400,1e-400]}` at path `a` returns count 3 with `+infinity`, `-infinity` and `+0.0`

#### Scenario: Token validation and error codes are unchanged
- **WHEN** `fun_json_token_as_double` is called with a null token, a STRING token, an out-of-range NUMBER token `1e309` or an out-of-range NUMBER token `1e-400`
- **THEN** the null token returns `ERROR_CODE_NULL_POINTER` and the STRING token returns `ERROR_CODE_JSON_TYPE_MISMATCH` (279)
- **AND** `1e309` returns no error with `+infinity` (bits `0x7ff0000000000000ULL`) and `1e-400` returns no error with `+0.0` (bits `0x0000000000000000ULL`)
