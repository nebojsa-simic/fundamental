# Proposal: json-double-exponent-bounds

## Why

Issue #38: `fun_json_token_as_double()` scales the mantissa with
`for (j = 0; j < (int)exp; j++) mult *= (exp_neg ? 0.1 : 10.0)`, so an
11-byte token such as `1e200000000` loops 200 million times (measured 299 ms
on Windows; 2.9 s at `-O2` for the 12-byte `1e2000000000` on Linux). The
exponent is also accumulated as a `double` and cast to `int`, so very long
exponents overflow or wrap, and the fraction loop multiplies `0.1`
repeatedly, losing accuracy. Exponent conversion must instead be linear in
the token length, with deterministic IEEE 754 binary64 range/precision per
the RFC 8259 interoperability statement.

## What Changes

- Rewrite the number-to-double conversion in `fun_json_token_as_double` to be
  O(token length): accumulate at most the first 17 significant decimal digits
  into a `double` mantissa (truncating further digits, not rounding), track
  the decimal scale separately, parse exponent digits once with an
  accumulator that saturates only relative to the tracked scale
  (`|scale| + 400`, so long-scale cancellation stays exact), and scale with a
  static nearest-binary64 table of powers of ten (`1e0`..`1e308`): multiply
  for nonnegative scale, divide (splitting scales below -308 into two
  divisions) for negative scale.
- Conversion targets IEEE 754 binary64 within the RFC 8259 interoperability
  range with a deterministic contract: in-range finite values follow the
  17-digit truncation and table-scaling procedure with exact expected doubles
  pinned in the spec scenarios; scale > 308 or multiplication overflow yields
  signed infinity; underflow/negative saturation yields signed zero; a zero
  mantissa short-circuits to signed zero for any exponent so `0 * infinity`
  never produces NaN. No new error code is introduced; out-of-range numbers
  are not errors.
- Keep `fun_json_query_double` and `fun_json_query_double_array` semantics
  unchanged; they inherit the bounded conversion because they call
  `fun_json_token_as_double`. Null-token and type-mismatch errors are
  unchanged.
- Document the bounded conversion contract in
  `include/fundamental/json/json.h` and add tests in `tests/json/test_json.c`
  covering every token and expected value in the spec scenarios through both
  `fun_json_token_as_double` and `fun_json_query_double` (plus the double
  array extractor), including the deterministic 37-digit-exponent value
  cases and a `1e2000000000` conversion timed with `fun_timing_now_ns()`
  under 1000 ms.
- Update `tests/json/build-windows-amd64.bat` and
  `tests/json/build-linux-amd64.sh` to add the existing timing arch unit
  (`arch/timing/windows-amd64/timing.c` and
  `arch/timing/linux-amd64/timing.c`) needed by `fun_timing_now_ns()`; neither
  script adds `-lm`.
- Add a `json-parser` spec requirement for JSON double extraction range,
  bounds and deterministic conversion.

No new public API, error code, library C source unit or library build-script
source list entry, heap allocation or arch-layer change is introduced. The
only build-script change is adding the existing timing unit to the two
`tests/json` test scripts. `src/json/tokenizer.c` keeps its existing two
project includes, adds no libc/libm calls and no allocation calls, verified by
source inspection on both platforms (the `tests/json` scripts add no `-lm`,
which additionally catches libm symbols on Linux; MinGW resolves math symbols
from its default CRT, so the link check alone is not sufficient on Windows).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `json-parser`: adds the JSON Double Extraction Range and Bounds requirement
  for `fun_json_token_as_double`, `fun_json_query_double` and
  `fun_json_query_double_array` (O(token length) conversion, deterministic
  17-digit truncation and power-of-ten scaling contract, relative exponent
  saturation, signed infinity/zero saturation, zero-mantissa short-circuit).

## Impact

- `include/fundamental/json/json.h`: documentation of the double extraction
  contract (O(len), 17-digit truncation, table scaling, range/saturation
  rules, unchanged null/type errors).
- `src/json/tokenizer.c`: replaces the double conversion in
  `fun_json_token_as_double` with the bounded parser and a static
  power-of-ten table (~2.5 KB read-only data); no new headers, libc/libm
  calls or allocations, no new translation unit.
- `tests/json/test_json.c`: new double extraction bounds/precision/timing
  tests.
- `tests/json/build-windows-amd64.bat` and
  `tests/json/build-linux-amd64.sh`: add the existing timing arch unit
  (`arch/timing/windows-amd64/timing.c`, `arch/timing/linux-amd64/timing.c`);
  no `-lm` added and no other source-list changes.
- No error-code, API, public-struct or streaming changes.
