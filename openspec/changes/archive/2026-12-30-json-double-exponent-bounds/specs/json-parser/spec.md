# Spec Delta

## ADDED Requirements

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
