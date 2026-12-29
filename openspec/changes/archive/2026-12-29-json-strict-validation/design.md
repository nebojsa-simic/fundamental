# Design: json-strict-validation

## Context

See `proposal.md` - Why and `specs/json-parser/spec.md` for the requirements.
Current state that shapes the design:

- `include/fundamental/json/json.h` exposes the public `FunJsonState`,
  `FunJsonToken`, token iteration, query helpers, extractors and the
  `FUN_JSON_MAX_DEPTH` limit. `FunJsonState` is a public struct and is
  fabricated by hand in `fun_json_query`, `fun_json_for_each`, the array
  extractors, `fun_json_init_at_path` and tests.
- `src/json/tokenizer.c` is the single parser. `json_parse_string` currently
  counts each escape as one logical character while pointing `token.value` at
  the raw bytes and ignoring the rest of an escape (`\q` is accepted, `\uXXXX`
  advances four bytes without checking hex digits or surrogates, raw control
  bytes and invalid UTF-8 pass through). Structural checks are partial: `}` and
  `]` are accepted without matching the current container, trailing commas are
  accepted, a missing comma after a value is not checked before parsing the
  next key/value, and the non-mutating scan stops at the first match so
  malformed content later in the document is never seen.
- `fun_json_query` fabricates a non-streaming state over `String data` and
  scans; `fun_json_query_*` and the array extractors are layered on it, and
  `fun_json_for_each` starts with `fun_json_query`. None of them mutate the
  input today (only `fun_json_compact` moves window bytes).
- `fun_json_token_copy_string` copies `token.length` raw bytes;
  `fun_json_query_string` delegates to it; `fun_json_query_string_array`
  copies raw spans with `token.length + 1` sizing.
- Existing spec language claiming tokenizer NUL termination and in-place
  mutation does not match the implementation; the raw-span contract replaces
  it so query, validation and tokenization can share one read-only scanner.
- Probe evidence in `round-00-propose/00-explore-spike.md`: the current literal
  parser completes `true`/`false`/`null` at a streaming window edge with no
  lookahead, while the number parser returns `FUN_JSON_INCOMPLETE`; one-shot
  `truex` currently emits BOOL then errors 276. Strict suffix validation makes
  that difference chunk-dependent, so both numbers and literals must wait for a
  following byte at a streaming window end.

## Goals / Non-Goals

**Goals:**

- One strict tokenizer/state machine shared by one-shot iteration, streaming,
  `fun_json_validate` and the query entry points - no second parser.
- Reject malformed strings (escapes, `\uXXXX`, surrogates, raw control bytes,
  invalid UTF-8) and malformed documents (root count, trailing content,
  unclosed/mismatched containers, comma/colon states, invalid numbers and
  literals, nesting limit) using existing JSON error codes.
- Keep token values as raw spans and decode escapes only in extraction, with
  overflow-safe NUL-terminated output and no heap allocation.
- Preserve streaming contracts: truncated token at window end yields
  `FUN_JSON_INCOMPLETE` with rollback; window-drained input still yields
  `FUN_JSON_TOKEN_END`; number root-scalar window-end semantics are unchanged
  and literals now follow the same window-end rule (complete only after a
  following boundary byte, so a file with only a scalar never completes); no
  new streaming EOF signal.
- Make every query entry point validate the whole document before returning a
  result; match keys by decoded value.

**Non-Goals:**

- No new error codes, no heap allocation, no new C source unit and no build
  script source-list changes.
- No new streaming EOF/incomplete signal; callers still detect tail truncation
  from their own input exhaustion and retained window.
- `fun_json_init_at_path` keeps its current prefix-scan contract (it does not
  validate the remainder of the document after the path), and
  `fun_json_find_key` validates only tokens it consumes. Strict token errors
  encountered while scanning still fail them.
- No API changes to `FunJsonState` beyond the one per-depth after-comma flag
  needed for trailing-comma rejection.

## Decisions

### D1. Public API and error code mapping

Add to `include/fundamental/json/json.h` in the Query section:

```c
// === Validation (Layer 2 - non-mutating) ===

ErrorResult fun_json_validate(String data, uint64_t len);
```

`data == NULL` returns `ERROR_CODE_NULL_POINTER` (checked before length).
`len == 0` with non-null data is an empty document and returns
`ERROR_CODE_JSON_PARSE_ERROR`. The check is bounded by `len`, reads no byte
past `len`, allocates nothing and never writes to `data`. Error codes are
reused:

| Condition | Error code |
| --- | --- |
| NULL `data` | `ERROR_CODE_NULL_POINTER` |
| Empty or whitespace-only document (non-null data) | `ERROR_CODE_JSON_PARSE_ERROR` (270) |
| Trailing non-whitespace content after the complete root value, any byte including `]`/`:` (`1 2`, `{} []`, `1]`, `1:2`, `true:`) | `ERROR_CODE_JSON_PARSE_ERROR` (270) |
| Unclosed object/array at end of non-streaming input | `ERROR_CODE_JSON_PARSE_ERROR` (270) |
| Malformed string content fully present: invalid escape, `\uXXXX` ended by a present non-hex byte/quote before four hex digits (`\u12"`, `\u12G4`), lone or unpaired surrogate, raw control byte `< 0x20`, invalid UTF-8 | `ERROR_CODE_JSON_PARSE_ERROR` (270) |
| String or `\u` escape cut off by non-streaming end of input with no closing quote/next byte and valid prefix (e.g. `"\u12` at EOF) | `ERROR_CODE_JSON_UNTERMINATED_STRING` (271) |
| Malformed number (`01`, `1.`, `1e`, `-`, `1x`, `1.2.3`, `1{`, `1[`, `1"`) | `ERROR_CODE_JSON_INVALID_NUMBER` (272) |
| Nesting deeper than `FUN_JSON_MAX_DEPTH` | `ERROR_CODE_JSON_NESTING_TOO_DEEP` (273) |
| Key followed by a non-colon byte where `:` is required | `ERROR_CODE_JSON_MISSING_COLON` (275) |
| Inside containers or during direct `fun_json_next` tokenization: mismatched/illegal closing delimiter, leading/duplicate/trailing comma, misplaced/illegal/duplicate colon (`{"a":1:2}`, `{"a"::1}`, `[1::2]`, `[1 ::2]`; root `1:2`/`true:` on the call after the root token), invalid literal or value start (`tru`, `nul`, `truex`, `true{`, `true[`, `true"`, `+1`, `.5`) | `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276) |
| Two values/elements/members without a comma (non-closer, non-colon byte after a completed value) | `ERROR_CODE_JSON_MISSING_COMMA` (277) |
| Number or literal ending at a streaming window end | `FUN_JSON_INCOMPLETE` with rollback (not an error) |

The first violation in byte order wins, with classification precedence:
for `fun_json_validate`, once the root value is complete, ANY remaining
non-whitespace byte is trailing content -> 270 regardless of what it is
(`1]`, `1:2`, `true:`, `{} []`, `1 2` all 270); this post-root trailing check
takes precedence over the tokenizer's contextual 276 rules. Inside containers
mismatched or illegal closing delimiters are `ERROR_CODE_JSON_UNEXPECTED_TOKEN`
(276) before missing-comma/colon rules (`{"a":1]`, `[1}` -> 276, while
`{"a":1 "b":2}`, `[1 2]` -> 277). An illegal/misplaced colon inside a container
is also 276, classified before the missing-comma rule: `:` is an accepted
token-boundary byte for numbers and literals, so `1`/`true` completes before
`:`, then the colon handler rejects `{"a":1:2}`, `[1::2]`, `[1 ::2]`, and
`{"a"::1}` with 276 (never 272 for the number or 277 for missing comma). In
direct `fun_json_next` tokenization `1:2` and `true:` yield NUMBER `1`/BOOL
`true` first and return 276 on the next call (the validator instead returns 270
as post-root trailing content). A key followed by an absent byte (end of input
after `{"a"`) yields `FUN_JSON_TOKEN_END` from `fun_json_next`, so
`fun_json_validate` reports the unclosed object as `ERROR_CODE_JSON_PARSE_ERROR`
(270), not `MISSING_COLON`. `ERROR_CODE_JSON_PARSE_ERROR` covers string content
failures, which have no dedicated existing code; no new error code is generated
so `error.h` and its tests are untouched.

Alternative considered: add dedicated invalid-escape/UTF-8 error codes. Rejected
because existing callers/tests already key on the JSON code set and the explore
scope keeps existing codes.

### D2. Validation reuses the strict tokenizer (no second parser)

Make `fun_json_next` / `json_next_internal` enforce string, number, literal and
structural strictness. Implement `fun_json_validate` as a loop over a stack
`FunJsonState` (non-streaming, non-mutating) that:

1. Calls `fun_json_next` for the root. `TOKEN_END` immediately means empty or
   whitespace-only input -> `ERROR_CODE_JSON_PARSE_ERROR`; an error propagates.
2. If the root is `OBJECT_START`/`ARRAY_START`, consumes tokens until the
   matching end returns `_depth` to 0; `TOKEN_END` while `_depth > 0` means an
   unclosed container -> `ERROR_CODE_JSON_PARSE_ERROR`.
3. If the root is a scalar (`STRING`, `NUMBER`, `BOOL`, `NULL`) it is complete
   after that token.
4. After the root is complete (scalar or container), skips only JSON whitespace
   (` `, `\t`, `\n`, `\r`) from `state._pos`; ANY remaining non-whitespace byte
   before `len` is trailing content -> `ERROR_CODE_JSON_PARSE_ERROR` (270),
   regardless of the byte (including `]`, `:`, `{`, `[`, `"`). The validator
   does not invoke the tokenizer/colon handler for trailing bytes, so this
   post-root check takes precedence over the tokenizer's contextual 276 rules:
   `fun_json_validate` returns 270 for `1]`, `1:2`, `true:`, `{} []` and `1 2`,
   while direct `fun_json_next` tokenization of root `1:2`/`true:` yields the
   NUMBER/BOOL token first and returns 276 on the next call, and inside
   containers mismatched closers and illegal colons are 276.

`fun_json_query` calls this validator first, then runs the existing path scan
over the now-validated document. The convenience extractors and array
extractors inherit it because they call `fun_json_query`; `fun_json_for_each`
calls `fun_json_query` before invoking any callback. Trade-off: two read-only
passes (validation plus path scan), acceptable for a bounded, non-allocating
API and simpler than trying to validate the suffix while returning a match.
Alternative considered: validate all content after the matched node by draining
the scan. Rejected because error precedence when the path is missing or matches
early would be harder to define and query results would depend on path lookup.
`fun_json_query` does not call `fun_json_validate` twice; `fun_json_for_each`
and extractors call only `fun_json_query`.

The tokenizer itself keeps yielding `FUN_JSON_TOKEN_END` when the cursor reaches
`_len` even inside a container, preserving streaming "window drained" and
non-streaming Layer 1 behavior; unclosed-container detection belongs to the
whole-document validator.

### D3. Structural strictness, follow bytes and streaming token boundaries

`json_next_internal` currently uses `_in_array[d]`, `_expecting_key[d]`,
`_expecting_value[d]`, `_expecting_comma[d]` and `_array_index[d]`. Reuse them
with these rules:

- Opening `{`/`[` checks `_depth >= FUN_JSON_MAX_DEPTH` first (unchanged).
- Add `bool _after_comma[FUN_JSON_MAX_DEPTH + 1]` to `FunJsonState`. It is set
  true after consuming a comma and false on container entry and after a value
  completes. It is the only new per-depth state; it distinguishes a fresh empty
  container (`{}`/`[]` legal closer) from one after a comma (closer illegal).
  `fun_json_next`'s streaming snapshot/rollback MUST include `_after_comma[d]`
  as the seventh restored value so a rollback restores it alongside the other
  per-depth slots (spec `Pending Token Rollback`). Initialize `_after_comma` at
  every state construction site: `fun_json_init` (slot 0 plus zero the array),
  container entry (`json_object`/`json_array` at `dc(state)`),
  `fun_json_init_at_path`, and the fabricated states in `json_query_scan`,
  `json_walk_number_array`, `fun_json_query_string_array` and
  `fun_json_for_each`. Tests that poison `FunJsonState` by bytes cover stale
  content automatically.
- Classification precedence for a non-whitespace byte:
  1. A closing delimiter whose type does not match the current container (`]`
     when `!in_array[d]`, `}` when `in_array[d]`) is always
     `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276), classified before missing-comma
     or missing-colon rules. Thus `{"a":1]` and `[1}` return 276.
  2. In an object after a key and awaiting `:`, a non-colon byte (including
     `}`) returns `ERROR_CODE_JSON_MISSING_COLON` (275); a missing colon never
     consumes the wrong byte. If input ends immediately after a key with no
     available next byte (`{"a"`), `fun_json_next` yields
     `FUN_JSON_TOKEN_END` in both one-shot and streaming window-end cases
     (unclosed container detection then belongs to `fun_json_validate`, which
     returns `ERROR_CODE_JSON_PARSE_ERROR` (270)). `MISSING_COLON` is returned
     only when a non-colon byte is actually present.
  3. Colon is legal only between an object key and its value (existing
     `Illegal Colon Rejection` rules). Everywhere else in tokenizer context - at
     root depth 0 or in an array, in an object where a key/value/comma is
     expected, or a second colon after a key (`{"a"::1}`) - a colon returns
     `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276). This colon classification runs
     BEFORE the missing-comma step so `{"a":1:2}` and `[1 ::2]` return 276, not
     277; `[1::2]` returns 276 after the number `1` completes at the colon
     boundary (never 272). In `fun_json_validate`, once the root value is
     complete, a root-level `:` after `1`/`true` is instead post-root trailing
     content classified by D2 step 4 as 270 (`1:2`, `true:` -> 270); container
     colon violations remain 276.
  4. Matching closers: `]` is legal only when `in_array[d]`, `_after_comma[d]`
     is false, and the array is either fresh (`_expecting_value[d]`, e.g. `[]`)
     or has a completed element (`_expecting_comma[d]`, e.g. `[1]`); `}` is
     legal only when `!in_array[d]`, `_after_comma[d]` is false, and the object
     is either fresh (`_expecting_key[d]`, e.g. `{}`) or has a completed member
     (`_expecting_comma[d]`, e.g. `{"a":1}`). A matching closer where a value
     is required (after `:`), or after a comma (`[1,]`, `{"a":1,}`), returns
     `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276).
  5. After a value is accepted at container depth `d`, the parent's
     `_expecting_comma[d]` is set and `_after_comma[d]` is cleared alongside
     it, whether the value is a scalar token or a container start
     (`OBJECT_START`/`ARRAY_START`). The next non-whitespace byte must be `,`
     or the matching closer; a colon is classified in step 3 as 276; any other
     byte (mismatched closers already handled in step 1) returns
     `ERROR_CODE_JSON_MISSING_COMMA` (277), e.g. `[1 2]`, `{"a":1 "b":2}`.
     `{"a":1]` and `[1}` return 276 from step 1, not 277.
  6. A comma is legal only when `_expecting_comma[d]` is true. A comma where a
     value/key is expected (leading `[,1]`, duplicate `[1,,2]` or
     `{"a":1,,"b":2}`) returns `ERROR_CODE_JSON_UNEXPECTED_TOKEN` (276).
     Trailing commas (`[1,]`, `{"a":1,}`) consume the comma legally, then the
     closer is rejected by step 4 because `_after_comma[d]` is true -> 276.
- Set `_after_comma[d]` false in the value branches (`json_value` path for
  array elements and object members) whenever ANY value is accepted at
  container depth `d` - scalar, `OBJECT_START` or `ARRAY_START` - alongside
  `_expecting_comma[d] = true`; do not wait for a scalar to complete, or valid
  nested containers after a comma (`[[1,2],[3]]`, `{"a":[1],"b":[2]}`,
  `{"a":1,"b":{}}`, existing `STREAM_DOC`/`COMPACT_DOC` fixtures) would leave
  the parent flagged and reject the matching closer. Container close (`}`/`]`)
  may also clear the parent flag. Set `_after_comma[d]` true when a comma is
  consumed at depth `d`.
- Keep yielding `FUN_JSON_TOKEN_END` whenever the cursor reaches `_len` (and no
  pending token), including after a key or after a comma; this preserves
  streaming `TOKEN_END` and non-streaming Layer 1 behavior.

Exact token-boundary follow-byte set for numbers and literals: JSON whitespace
(` `, `\t`, `\n`, `\r`) or `,`, `]`, `}`, `:`. `:` ends the number/literal
token and is left for the next call; during direct `fun_json_next` tokenization
the colon handler then returns 276 when the colon is in an illegal position
(inside containers: `{"a":1:2}`, `[1::2]`, `[1 ::2]`; at root, `1:2`/`true:`
return 276 on the call after the NUMBER/BOOL token), and `fun_json_validate`
instead applies its post-root trailing-content rule (D2) returning 270 for root
`1:2`/`true:`. `:` is never treated as an attached number/literal suffix error.
`{`, `[`, `"`, `.`, letters/digits and any other byte are NOT token
boundaries. Numbers enforce `-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?`;
`+1` and `.5` are not dispatched to number parsing and return
`UNEXPECTED_TOKEN` (276). A number followed by a byte outside the allowed set
returns `ERROR_CODE_JSON_INVALID_NUMBER` (272) (`1x`, `1{`, `1[`, `1"`,
`1.2.3`). Literals match `true`/`false`/`null` exactly; a mismatch or an
attached byte outside the allowed set returns `ERROR_CODE_JSON_UNEXPECTED_TOKEN`
(276) (`tru`, `nul`, `truex`, `true{`, `true[`, `true"`), and no token is
yielded for the invalid literal.

Streaming token boundaries (settled after the probe in
`round-00-propose/00-explore-spike.md`): for both numbers and literals, a
grammar-complete token at a streaming window end has no following byte yet, so
`fun_json_next` returns `FUN_JSON_INCOMPLETE` with the existing pending-token
rollback until a following byte proves the token ended. A following byte from
the allowed set completes the token (and is left for the next call); a
following byte outside the set returns the 272/276 error with no token emitted.
In non-streaming mode, end of input proves the end and completes the token, so
one-shot `42`/`true`/`false`/`null` complete and one-shot `truex` errors 276 on
the first call without yielding BOOL. This unifies numbers and literals (the
probe showed the current literal parser completing at a window edge while the
number parser returns `FUN_JSON_INCOMPLETE`, which would make `truex` split as
`true|x` emit BOOL then error, differing from one-shot) and extends the base
`Root scalar at the end of a window` rule consistently: a file containing only
a scalar (`42` or `true`) never completes in streaming mode.

### D4. Strict string validation (one-shot and streaming)

Validate STRING and KEY tokens in `json_parse_string` with a single scan over
the raw bytes between quotes. The token's `value`/`length` are finalized only
when the closing quote is accepted; while scanning, track raw start and raw
length (byte count between quotes). Reject a fully present violation with
`ERROR_CODE_JSON_PARSE_ERROR` (a string/escape cut off by non-streaming input
end with a valid prefix is the `ERROR_CODE_JSON_UNTERMINATED_STRING` (271)
exception described below):

- raw byte `< 0x20`;
- escape other than `"`, `\`, `/`, `b`, `f`, `n`, `r`, `t`, `u`;
- `\u` followed by a present non-hex byte (including a closing quote) before
  four ASCII hex digits were read (`\u12"`, `\u12G4`) -> 270; a `\u` escape
  cut off by non-streaming end of input with no closing quote/next byte and a
  valid prefix (`"\u12` at EOF) -> 271;
- lone low surrogate (`DC00..DFFF`), high surrogate (`D800..DBFF`) not
  immediately followed by `\u` plus a low surrogate, or high surrogate followed
  by any non-low-surrogate escape/character;
- UTF-8 raw bytes that are not well-formed: invalid lead bytes (`C0`, `C1`,
  `F5..FF`), truncated multi-byte sequences, stray continuation bytes
  (`80..BF`), overlong encodings, UTF-8-encoded surrogates, code points above
  `U+10FFFF`. Continuation bytes required by a lead byte must be present and in
  range; a byte that cannot continue the sequence decides invalidity
  immediately. Raw valid multi-byte sequences are copied unchanged by
  extraction.

Streaming semantics: the scanner distinguishes "not enough bytes in the window
to decide" from "invalid content fully present". At the window end for a
streaming state, an unterminated string, an escape split after `\`, a `\uXXXX`
shorter than four digits, a high surrogate whose second escape is incomplete, or
a multi-byte UTF-8 sequence cut at the window edge returns
`FUN_JSON_INCOMPLETE` with no error, letting the existing `fun_json_next`
snapshot/rollback restore the token start. Once a byte is present that proves
the content invalid (e.g. `\q`, a non-hex digit before four `\u` hex digits
were read, a lone low surrogate, a continuation byte of the wrong range, a raw
control byte, a closing quote after an invalid/truncated sequence), return
`ERROR_CODE_JSON_PARSE_ERROR` immediately even in streaming mode. In
non-streaming mode, reaching end of input while still inside a string with a
valid prefix returns `ERROR_CODE_JSON_UNTERMINATED_STRING`; an invalid sequence
detected before that wins (`ERROR_CODE_JSON_PARSE_ERROR`), in first-violation
byte order - e.g. a raw NUL/control byte inside an otherwise unterminated
string returns 270, not 271.

Surrogate-pair decoding produces one code point
`0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00)` encoded as 4-byte UTF-8.
Non-surrogate `\uXXXX` encodes `U+0000..U+FFFF` as 1-3 UTF-8 bytes, including
`U+0000` as a literal 0x00 byte.

Alternative considered: validate only on copy/extraction and leave tokenization
permissive. Rejected because the explore contract requires strict STRING/KEY
validation in tokenization and streaming, and queries/validate must reject
malformed documents without extracting.

### D5. Raw token span contract and header docs

`FunJsonToken.value`/`token.length` for STRING and KEY are the pointer to the
first byte after the opening quote and the raw byte count between the quotes;
escapes stay intact and the span is not NUL-terminated. This applies to
tokenizer tokens, query tokens and streaming tokens. Document in
`json.h`:

- STRING/KEY raw span and non-NUL-termination; callers use `token.length` or a
  decoded copy.
- `fun_json_validate` contract, non-mutation, bounded/no-heap and error mapping.
- `fun_json_query` and every `fun_json_query_*`/array extractor/`for_each`
  validate the whole document first and return the validation error for a
  malformed document anywhere.
- `fun_json_token_copy_string`/`fun_json_query_string` decode escapes to UTF-8,
  `out_size` includes the NUL, `decoded_len + 1 > out_size` returns
  `ERROR_CODE_BUFFER_TOO_SMALL` without modifying `out`, and `\u0000` yields an
  embedded NUL with the terminator at `out[decoded_len]`.
- `fun_json_query_string_array` decodes each string and checks capacity against
  decoded length plus one; it stops before the first element that would not fit
  and never truncates mid-string. NUL-terminated walking cannot distinguish an
  embedded NUL from an element boundary.
- `fun_json_find_key`, `fun_json_query` and `fun_json_init_at_path` match
  decoded key values (`json_query_scan` is shared by query and
  `fun_json_init_at_path`); keys containing `\u0000` cannot match a path
  segment. `fun_json_token_value_equals` compares decoded STRING/KEY values and
  raw bytes for other tokens; expected strings are NUL-terminated so decoded
  `\u0000` cannot match.
- Buffer mutability: `char *data` is retained only for API compatibility and
  because `fun_json_compact` moves bytes in a streaming window; initialisation,
  tokenization, query, `fun_json_validate` and all extractors never modify
  input bytes. Document this in `json.h` beside `fun_json_init` and
  `fun_json_validate`.
- Streaming strict validation: truncated string token at window end remains
  `FUN_JSON_INCOMPLETE`; wholly present invalid content errors immediately;
  numbers and literals at a window end also yield `FUN_JSON_INCOMPLETE` until a
  following allowed byte proves the token ended (non-streaming EOF proves the
  end and completes the token); window-drained `TOKEN_END` is unchanged.

Existing spec claims of in-place NUL insertion are stale; the spec delta
updates them to the non-mutating raw-span contract so one scanner can serve
tokenization, validation and non-mutating queries.

### D6. Decoding helpers with no heap

Add a static helper in `tokenizer.c`:

```c
static ErrorResult json_decode_string(const char *raw, uint64_t raw_len,
                                      char *out, uint64_t out_cap,
                                      uint64_t *decoded_len);
```

A measurement pass with `out == NULL` computes `decoded_len` (and validates the
span defensively, though module tokens are already validated). The write pass
only runs after the caller checks `decoded_len + 1 <= out_cap`, so
`ERROR_CODE_BUFFER_TOO_SMALL` returns before touching `out` (no partial write).
Decoding walks the raw span: unescaped bytes copy verbatim; simple escapes map
to `"`, `\`, `/`, `0x08`, `0x0C`, `0x0A`, `0x0D`, `0x09`; `\uXXXX` encodes the
code point as UTF-8, combining a `\u` high/low pair into one 4-byte sequence.
The caller writes `out[decoded_len] = '\0'` after the decoded bytes, so an
embedded NUL from `\u0000` is preserved and the terminator is placed at the
true end.

Use it from `fun_json_token_copy_string` (arguments NULL -> NULL_POINTER,
non-STRING/KEY -> TYPE_MISMATCH, then measure/check/copy) and from
`fun_json_query_string` (already delegates to `fun_json_token_copy_string`).
`fun_json_query_string_array` measures each element, checks
`buf_pos + decoded_len + 1 <= buffer_size`, stops the loop before copying an
element that does not fit (returning the count copied so far with no error, as
today), copies decoded bytes and writes NUL, then advances by
`decoded_len + 1`.

Alternative considered: decode in place in the token buffer. Rejected because
queries are non-mutating on `String data` and output buffers have explicit
sizes.

### D7. Decoded key matching and `fun_json_token_value_equals`

Add a second helper `json_raw_equals_decoded(raw, raw_len, expected,
expected_len)` that streams the decode and compares each decoded byte against
`expected` using the same UTF-8 encoding logic without a buffer. Compare lengths
first by measuring or fail early on mismatch; a counter of decoded bytes is
checked against `expected_len` so no overflow or read past either span occurs.
Use it:

- in `fun_json_find_key` for the KEY token at the requested depth;
- in `json_query_scan` for object path segments. `json_query_scan` is used by
  both `fun_json_query` and `fun_json_init_at_path`, so both match decoded
  keys. Path segments are plain UTF-8 bytes from the NUL-terminated `path` and
  are not JSON-escaped; numeric segments keep today's array-index behavior. A
  key containing `\u0000` decodes to a NUL byte and cannot match a C-string
  path segment (`{"a\u0000b":1}` never matches path `ab`).

`fun_json_token_value_equals`: for `FUN_JSON_STRING` and `FUN_JSON_KEY`, return
`json_raw_equals_decoded(token->value, token->length, expected,
fun_string_length(expected))`; for all other tokens keep the existing raw
`value`/`length` comparison (NUMBER raw text; NULL/BOOL/containers with NULL or
missing value return false as today). Document that `expected` is
NUL-terminated, so decoded values containing `\u0000` never compare equal.
Alternative considered: keep `value_equals` raw-only. Rejected because callers
comparing against decoded expectations after the decode contract change would
get false negatives; decoded comparison matches the module's semantic value.

### D8. `fun_json_init_at_path` and Layer 1 helpers

Do not add whole-document validation to `fun_json_init_at_path` or
`fun_json_find_key`; they remain Layer 1 helpers that validate tokens while
scanning. This preserves the existing "Path Initialisation Boundary Safety"
requirements (empty path over whitespace-only documents must still return
`ERROR_CODE_JSON_PATH_NOT_FOUND` via the depth check, etc.) and keeps the
existing truncated-document tokenizer behavior used by streaming callers.
Strict string/number/literal/structural checks still apply to tokens they
consume because the tokenizer is shared, and `fun_json_init_at_path` inherits
decoded key matching through the shared `json_query_scan`.

## Risks / Trade-offs

- [New `FunJsonState._after_comma` field can be read uninitialized from a
  fabricated or poisoned state] -> Initialize it at every construction site
  listed in D3 (including container entry and `fun_json_init`), include it in
  `fun_json_next` snapshot/rollback, and cover with poisoned-state and chunked
  parse tests.
- [Existing tests assert logical length on escaped strings] -> Update
  `test_string_escapes`/`test_unicode_escape` expectations to raw lengths and
  add decoded-copy assertions; run the whole `tests/json` suite.
- [Query double-scans large documents] -> Both passes are linear, bounded by
  `len`, allocation-free and read-only; acceptable for the correctness contract
  and simpler error precedence.
- [Streaming invalid-vs-truncated classification could regress rollback] ->
  Decide incompleteness strictly at window edges for token-internal prefixes;
  numbers and literals also wait for a following byte at a window end per the
  settled spike. Existing streaming equivalence/compaction/pending-token tests
  must keep passing, plus new chunked escaped-string, literal/number boundary
  and streaming invalid-content tests.
- [Literal window-end change affects callers feeding a bare trailing literal
  without a delimiter] -> This matches the existing base rule for root scalars
  (`42` never completes without a following byte); document it in `json.h` and
  cover `42`/`true`/`false`/`null` root-scalar streaming tests.
- [Decoded string may be smaller or larger than raw in caller expectations] ->
  `decoded_len + 1 <= out_size` is checked by a measure pass before writing;
  too-small buffers leave output untouched. String arrays stop before an
  element that does not fit (no partial truncation).
- [Decoded key matching for embedded NUL keys] -> Path strings and expected
  strings cannot contain embedded NUL; document that such keys cannot be
  matched by path and never equal `value_equals`.

## Migration Plan

- Update `test_string_escapes`/`test_unicode_escape` and any other test that
  assumed decoded `token.length` to the raw-span + decoded-copy contract, then
  add the new validation/decoding/query/streaming tests in the same suite.
- Existing valid documents and unescaped string values keep the same results;
  callers that relied on raw escape bytes from extraction now receive decoded
  UTF-8 (the intended fix). Marked **BREAKING** in the proposal.
- Rollback: the change is confined to `json.h`, `src/json/tokenizer.c`,
  `tests/json/test_json.c` and the spec; no data migration or dependency changes.
- Archive with `openspec archive json-strict-validation` after the review, QA
  and security gates; QA owns the full platform matrix, format/build-script
  gates, OpenSpec validation and the `fundamental-cli` vendored smoke test.
