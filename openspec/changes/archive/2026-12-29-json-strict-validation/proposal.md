# Proposal: json-strict-validation

## Why

Issue #34: callers need strict, UTF-8-aware JSON parsing and decoded string
values without heap allocation. Today the module accepts malformed strings
(invalid escapes such as `\q`, non-hex or truncated `\uXXXX`, invalid surrogate
pairs, raw control bytes below 0x20 and invalid UTF-8), accepts whole-document
violations (trailing garbage, unclosed objects/arrays, mismatched delimiters,
missing or trailing commas, nesting deeper than `FUN_JSON_MAX_DEPTH`) when
querying, and returns raw escape bytes from extraction helpers - for example
`"v1.0\"rc\"\u002d1"` is returned truncated as `v1.0\"rc\"` instead of
`v1.0"rc"-1`.

## What Changes

- Add strict string validation for STRING and KEY tokens in one-shot and
  streaming tokenization: reject invalid escapes, malformed or non-hex
  `\uXXXX`, invalid or lone surrogate pairs, raw control bytes below 0x20 and
  invalid UTF-8. A token merely truncated at a streaming window end still
  yields `FUN_JSON_INCOMPLETE` with rollback intact; wholly present invalid
  content returns an error immediately. Strict tokenizer grammar reuses
  existing error codes with explicit precedence inside containers and direct
  tokenization (mismatched/illegal closers and illegal/misplaced colons are 276
  before missing-comma rules; numbers and literals end at JSON whitespace, `,`,
  `]`, `}`, `:` or non-streaming EOF; attached bytes outside that set are
  invalid number/literal suffixes). `fun_json_validate` instead treats any
  non-whitespace byte after a complete root value as trailing content (270).
- In streaming mode, a grammar-complete number or literal at a window end
  yields `FUN_JSON_INCOMPLETE` with rollback until a following byte proves the
  token ended (non-streaming EOF proves the end); root-scalar completion now
  applies consistently to numbers and literals.
- **BREAKING** State the token contract: `FunJsonToken.value` / `token.length`
  for STRING and KEY are the raw byte span between the quotes (escapes intact,
  byte length) and are not NUL-terminated; callers that used the previous
  logical length or raw escape bytes from extraction must switch to
  `token.length` / decoded extraction.
- Decode escapes to UTF-8 in `fun_json_token_copy_string` and
  `fun_json_query_string`, including surrogate pairs to one code point / UTF-8
  sequence. `out_size` includes the terminating NUL; `decoded_len + 1 <=
  out_size` is required or `ERROR_CODE_BUFFER_TOO_SMALL` is returned with no
  partial write. `\u0000` decodes to an embedded NUL and the terminator follows
  the full decoded length.
- Decode each element in `fun_json_query_string_array`; each output is
  NUL-terminated and sized by decoded length plus one. The extractor stops
  before the first element that does not fit, writes no partial element, and
  returns the count copied so far with no error (it does not return
  `ERROR_CODE_BUFFER_TOO_SMALL`). Embedded NULs from `\u0000` are preserved
  and are indistinguishable from element boundaries when walking with
  NUL-terminated strings.
- Add `ErrorResult fun_json_validate(String data, uint64_t len)`: bounded,
  non-mutating, no-heap whole-document validation requiring exactly one root
  value followed only by optional whitespace. Reject empty or whitespace-only
  input, trailing tokens or garbage, unclosed containers, mismatched
  delimiters, comma/colon violations, invalid numbers/literals/strings and
  nesting beyond `FUN_JSON_MAX_DEPTH`, reusing existing JSON error codes.
- Make `fun_json_query`, every `fun_json_query_*` convenience and array
  extractor and `fun_json_for_each` validate the whole document first, so a
  malformed document anywhere (including after the queried path) fails with
  the validation error instead of producing a result.
- Match keys by decoded value in `fun_json_find_key`, query paths and
  `fun_json_init_at_path` paths (`"a\u0062"` matches path segment `ab`);
  `fun_json_token_value_equals` compares decoded values for STRING and KEY
  tokens and raw bytes otherwise.
- Document all contracts in `include/fundamental/json/json.h` and update the
  `json-parser` spec delta and `tests/json` (Windows and Linux).

No new error codes, no new C source units, no heap allocation and no second
parser are introduced. Streaming "window drained yields `TOKEN_END`" is
unchanged and no new streaming EOF signal is added; root scalar completion
(a following whitespace/delimiter byte is needed) now applies consistently to
numbers and literals.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `json-parser`: adds strict string and whole-document validation, the
  `fun_json_validate` API, the raw-span versus decoded-extraction contract,
  full-document validation for query entry points, and decoded key matching
  and token value equality.

## Impact

- `include/fundamental/json/json.h`: new `fun_json_validate` declaration and
  contract documentation for tokens, queries, validation, decoding and key
  matching.
- `src/json/tokenizer.c`: strict string validation, strict grammar state,
  whole-document validation shared by the new API and query entry points, and
  escape decoding for extraction; no new translation unit and no changes to
  build-script source lists.
- `tests/json/test_json.c`: existing raw/escaped length assertions updated to
  the raw-span contract plus new strict-validation, decoding, query and
  streaming cases; `build-windows-amd64.bat` and `build-linux-amd64.sh` keep
  their current source lists.
- `FunJsonState`: gains a per-depth after-comma flag; every state initializer
  (library and test) is updated.
- No error-code changes, no arch-layer changes, no heap allocation.
