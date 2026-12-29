# Design: json-double-exponent-bounds

## Context

See `proposal.md` - Why and `specs/json-parser/spec.md` for the requirements.
Current state that shapes the design:

- `fun_json_token_as_double` in `src/json/tokenizer.c` parses the integer and
  fraction digits into a `double` directly and multiplies the fraction by a
  repeated `0.1`, then parses the exponent as a `double` and runs
  `for (j = 0; j < (int)exp; j++) mult *= (exp_neg ? 0.1 : 10.0)`.
  Cost is proportional to the exponent value, `(int)exp` conversion of huge
  exponents is undefined, and long fractions lose precision.
- `fun_json_query_double` and `fun_json_query_double_array` (via
  `json_walk_number_array`) delegate to `fun_json_token_as_double`; the
  tokenizer accepts arbitrary-length number tokens, so exponent length and
  exponent magnitude are unbounded by the tokenizer.
- `src/json/tokenizer.c` currently includes only `fundamental/json/json.h`
  and `fundamental/string/string.h`, calls no libc/libm functions and
  allocates no heap. This change must preserve that: the invariant is checked
  by source inspection (no new includes, no libm/libc symbols, no allocation
  calls) and by the fact that both `tests/json` build scripts link without
  `-lm` (they gain only the existing timing arch unit for `fun_timing_now_ns`).
  The test source policy also bans `<math.h>` and `<stdlib.h>` in
  `tests/json`; tests must check signed zero/infinity without them.
- Explore spike (`round-00-propose/00-explore.md`, spike2.c in the temp
  workdir) validated this bounded parser against `strtod` on the listed tokens
  and found a 309-entry nearest-binary64 power-of-ten table avoids the 1 ulp
  error and max-double overflow seen with exponentiation by squaring. The
  spec scenarios now pin the exact expected doubles for every listed token;
  `strtod` is no longer the contract (see D3).

## Goals / Non-Goals

**Goals:**

- Conversion time and work are O(token length), independent of the numeric
  exponent value and of how many exponent digits there are.
- Deterministic binary64 conversion contract: 17-significant-digit truncation
  (not rounding), separate decimal scale, nearest-binary64 power-of-ten
  multiply/divide scaling, relative exponent saturation, exact expected
  doubles pinned in the spec scenarios for every listed token; defined signed
  infinity/zero saturation outside binary64 range; zero mantissas stay signed
  zero.
- No new API, error code, allocation, tokenizer translation unit or streaming
  behavior change; no new libc/libm dependency in `tokenizer.c`; one shared
  implementation used by the token extractor, scalar query and array
  extractor.

**Non-Goals:**

- Correctly-rounded (strtod-style) decimal-to-binary64 conversion for all
  inputs, or any `strtod` rounding guarantee beyond the stated 17-digit
  truncation and table-scaling procedure. RFC 8259 interoperability permits
  limiting precision, and the spec pins exact doubles for listed tokens plus
  the deterministic procedure for others.
- Arbitrary-precision decimal conversion, a new public entry point or error
  code for out-of-range values, or changes to `fun_json_token_as_int` /
  number tokenization grammar.
- Changing query/array extraction semantics beyond the double conversion
  (path lookup, validation, type mismatch and count behavior stay as
  specified).

## Decisions

### D1. Bounded decimal parser with separate decimal scale

Replace the body of `fun_json_token_as_double` with a parser that keeps only
one bounded `double` accumulator and an `int64_t` decimal exponent `scale`
such that `value = mantissa * 10^scale`:

- Record the leading `-` sign (grammar allows `-` only, not `+`). Accumulate
  kept digits sequentially into the binary64 `mantissa` in Horner form:
  `mantissa = mantissa * 10.0 + (double)digit` (left-to-right binary64
  rounding at each step), only while fewer than 17 significant digits have
  been kept. Leading zeros do not count as significant digits. This pins the
  deterministic result for `99999999999999999` to
  `0x1.6345785d8a001p+56` (a one-shot integer conversion would give
  `0x1.6345785d8a000p+56`). Integer digits after the 17-digit cap increment
  `scale` instead of touching `mantissa`.
- For fraction digits: leading zeros before the first significant digit
  decrement `scale` (so `0.001` keeps scale `-3`); kept digits accumulate into
  `mantissa` with the same Horner step and decrement `scale`; fraction digits
  after the 17-digit cap are ignored (truncation, not rounding).
- Explicit exponent: parse optional `+`/`-` and digits (see D2 for saturation).
- The 17-digit cap matches binary64 precision (17 significant decimal digits
  round-trip binary64), keeps the mantissa in a bounded range (`< 1e17`) and
  makes every scan strictly single-pass over the token bytes.

Alternative considered: accumulate all digits into a wider integer or exact
big-decimal mantissa. Rejected: arbitrary precision is out of scope, adds
limb arithmetic and unbounded state, and RFC 8259 permits limiting precision.

### D2. Exponent parsing saturates relative to the tracked decimal scale

Fixed-cap saturation (e.g. at `1000000`) is wrong: `0.` followed by 1,000,001
zeros then `1e1000002` has fraction scale `-1000002`; with a fixed 1,000,000
cap the exponent becomes 1,000,000 and the result is `0.01` instead of `1.0`.
Instead saturate the explicit exponent accumulator **relative to `|scale|`**
after the mantissa/fraction digits have been scanned:

- Compute `cap = |scale| + 400` (nonnegative, `int64_t`; `scale` changes by at
  most one per mantissa/fraction digit byte, so `cap` fits comfortably in
  `int64_t` for any realizable token length).
- Scan every exponent digit once. While the accumulated magnitude `e <= cap`,
  update `e = e * 10 + digit`; once `e > cap`, keep scanning the remaining
  digits without arithmetic. `e` therefore never exceeds `10 * cap + 9`, so it
  cannot overflow `int64_t` while cost stays O(token length).
- Apply the exponent sign to obtain the final net scale: `scale + e` for a
  positive exponent, `scale - e` for a negative exponent.
- Correctness of the relative cap: if the true exponent magnitude `E <= cap`,
  every prefix of its digits is `<= E <= cap`, so `e` is accumulated exactly
  and the net scale is exact. This keeps cancellation cases exact, e.g. the
  two 1,000,012-byte tokens in the spec's "Long decimal scale cancelled by a
  large exponent stays exact" scenario both yield `1.0`. If `E > cap`, the
  accumulator stops above `cap` at a value `e > cap = |scale| + 400`; then a
  positive exponent gives `scale + e > scale + |scale| + 400 >= 400 > 308`
  (signed infinity) and a negative exponent gives
  `scale - e < scale - |scale| - 400 <= -400 < -340` (signed zero). Adding
  further digits only increases `E`, so saturation cannot change the result.

Alternative considered: parse the exponent as `double` (current code) or
reject overlong exponents. Rejected: `(int)double` conversion is undefined
for large magnitudes and rejection would change accepted grammar/error
behavior.

### D3. Static nearest-double power-of-ten table and deterministic scaling

Add a file-static `const double` table of 309 entries holding the nearest
binary64 value for `10^0`..`10^308` (decimal literals `1e0`..`1e308` are
correctly rounded by the compiler; ~2.5 KB read-only data).

This defines the deterministic conversion contract for in-range finite values,
matching the spec requirement (including its `scale > 308` -> signed infinity
guard before any table access, and the left-to-right binary64 mantissa
accumulation from D1 that pins `99999999999999999` in the spec's fractional
scenario):

1. **Zero mantissa short-circuit**: if `mantissa == 0.0`, return
   `sign * 0.0` (i.e. `+0.0` or `-0.0`). This MUST happen before any table
   scaling so `0 * infinity` never produces NaN, and it keeps signed zero for
   `-0`, `-0e999...` and `-0.0e-999...`.
2. **Overflow**: if `scale > 308`, return signed infinity (mantissa is at
   least 1, so the value is at least `1e309`, above binary64 max). `scale <=
   308` with a large mantissa may still overflow during the multiply (e.g.
   `10e308`); IEEE multiplication naturally yields signed infinity.
3. **Nonnegative scale** (`0 <= scale <= 308`): multiply `mantissa` by
   `table[scale]`.
4. **Negative scale**: let `n = -scale`. If `n <= 308`, divide `mantissa` by
   `table[n]`. If `308 < n <= 340`, split into two steps,
   `(mantissa / table[308]) * (1.0 / table[n - 308])`, so subnormals such as
   `5e-324` and `1e-323` are produced without underflowing early. If
   `n > 340`, return signed zero: even the largest 17-digit mantissa
   (`< 1e17`) times `10^-341` is `< 1e-324`, below half the smallest binary64
   subnormal.
5. Apply `sign` last as `sign * value` so signed zero and signed infinity
   carry the token's sign.

Every branch after parsing does O(1) work (at most two table operations), so
total cost is O(token length) regardless of the exponent digits' magnitude.
The procedure is deterministic: two conforming implementations produce the
same binary64 result for every token. It is not correctly rounded for
arbitrary inputs (digits after the first 17 significant digits are truncated,
and negative scaling is a division rather than a pre-rounded negative power),
so the spec pins the exact expected doubles for every listed token instead of
saying "accurate" or comparing to `strtod`. For example, `1e-307` under this
contract is `0x1.1fa182c40c60ep-1020` (one ulp above the nearest binary64
literal) and the spec's fractional scenario pins that token and value, which
is also why the in-range normal-boundary token is
`2.2250738585072014e-308` (`0x1p-1022`).

Alternative considered: exponentiation by squaring over the table or repeated
multiplication. Rejected: squaring alone gave a 1 ulp high `1e308` and
overflowed `1.7976931348623157e308` in the spike, and repeated multiplication
is again proportional to the exponent. Alternative considered: a second table
of `10^-1`..`10^-324` (~5 KB total) to use multiplication only. Rejected for
size; the deterministic divide/split procedure is pinned by the spec's exact
expected doubles.

### D4. Symbol construction without libm/math.h and verifiable no-libc/no-heap invariant

Do not include `<math.h>` or call libm; keep `src/json/tokenizer.c` free of
new headers, libc/libm calls and allocations. Signed zero comes from
`sign * 0.0`. Signed infinity is produced by table-scaled multiplication that
overflows (`mantissa * table[308] * 10.0` or an equivalent runtime overflow)
rather than `INFINITY`; no division-by-zero literal or `NaN` constant is
needed, and the zero-mantissa short-circuit prevents NaN from `0 * inf`.

The invariant is verifiable rather than an unbacked claim: source inspection
is the required check on both platforms. `src/json/tokenizer.c` keeps only
its existing two project includes, adds no `#include` of `<math.h>`/
`<stdlib.h>` or any libc/libm symbol (e.g. `pow`, `sqrt`, `isinf`, `signbit`,
`strtod`) and no `fun_memory_allocate` or other allocation call. Neither
`tests/json` build script adds `-lm`; on Linux that link additionally fails
on unresolved libm symbols, but on Windows MinGW GCC resolves math symbols
from its default CRT, so omitting `-lm` is not a libm check on Windows and
source inspection is what enforces the invariant there. Task 1.2 verifies
the source inspection explicitly.

### D5. Shared conversion and unchanged API/error contract

Only `fun_json_token_as_double` changes; `fun_json_query_double` and
`json_walk_number_array` (`fun_json_query_double_array`) already call it and
need no logic change. Token validation stays first: null token ->
`ERROR_CODE_NULL_POINTER`; non-`FUN_JSON_NUMBER` ->
`ERROR_CODE_JSON_TYPE_MISMATCH` (279). Out-of-range exponents are valid
NUMBER tokens that yield infinity/zero with no error. Document the O(len)
behavior, 17-digit truncation and table scaling contract, binary64
range/precision, signed infinity/zero and zero-mantissa rules beside the
declarations in `include/fundamental/json/json.h`.

### D6. Tests in `tests/json` without banned stdlib

Extend `tests/json/test_json.c` in the existing `fun_console_*` style. The
canonical token matrix and exact expected doubles are the spec's scenarios
(`### Requirement: JSON Double Extraction Range and Bounds`); do not
re-enumerate them here. Test obligations derived from the spec:

- Cover every token and expected value in the spec Requirement's scenarios
  through both `fun_json_token_as_double` and `fun_json_query_double` (plus
  `fun_json_query_double_array` for the array scenario), including the
  runtime-constructed ~1 MB scale-cancellation tokens (allocate with
  `fun_memory_allocate` and fill with loops; do not embed a 1 MB literal).
- Compare finite results using `==` against exact binary64 hex float literals
  (e.g. `0x1.91eb851eb851fp+1`) or exact bit constants; compare infinities
  and signed zeros by binary64 bit pattern: copy the double's 8 bytes into a
  `uint64_t` with `fun_memory_copy(&value, &bits, sizeof(bits))` (checking
  the returned error) and compare against exact constants: `+infinity`
  `0x7ff0000000000000ULL`, `-infinity` `0xfff0000000000000ULL`, `+0.0`
  `0x0000000000000000ULL`, `-0.0` `0x8000000000000000ULL`. Do not use
  `1.0 / v < 0.0` for infinities (it is false for both `+infinity` and
  `-infinity`). No `<math.h>`, `isinf`/`signbit` or banned stdlib headers or
  calls per the test source policy.
- Complexity/range criterion: use `fun_timing_now_ns()` from
  `fundamental/timing/timing.h` to time both exponent branches: converting
  the positive 12-byte token `1e2000000000` (assert `+infinity` bits,
  elapsed `< 1000000000` ns) and the negative 13-byte token `1e-2000000000`
  (assert `+0.0` bits `0x0000000000000000ULL`, elapsed `< 1000000000` ns),
  via `fun_json_token_as_double` and via `fun_json_query_double` on
  `{"x":1e2000000000}` / `{"x":1e-2000000000}`. Also assert the
  deterministic 37-digit exponent token values (`+infinity` / signed zero):
  they exercise the exponent saturation/overflow path, while the timing
  budget independently catches the old linear loop (no claim is made about
  the old undefined `(int)exp` cast's return value). Timing needs the arch
  unit added to both `tests/json` build scripts:
  `%PROJECT_ROOT%\arch\timing\windows-amd64\timing.c` in
  `build-windows-amd64.bat` and
  `$PROJECT_ROOT/arch/timing/linux-amd64/timing.c` in
  `build-linux-amd64.sh` (neither script adds `-lm`; on Linux that
  additionally catches libm symbols, on Windows source inspection is the
  check). The 1000 ms budget is far below the old loop's ~2.9 s at `-O2` for
  `1e2000000000` and much slower at the tests' `-O0`.
- The spec's fractional scenario also pins the left-to-right binary64 Horner
  accumulation token `99999999999999999` -> `0x1.6345785d8a001p+56`.
- Keep existing `test_extract_double` (`3.14`) and `test_double_array`
  (`[1.0,1.0,0.0]`) expectations passing unchanged, and add the error-code
  assertions for the spec's "Token validation and error codes are unchanged"
  scenario: null token -> `ERROR_CODE_NULL_POINTER`, STRING token ->
  `ERROR_CODE_JSON_TYPE_MISMATCH` (279), `1e309` -> no error with `+infinity`
  bits `0x7ff0000000000000ULL`, and `1e-400` -> no error with `+0.0` bits
  `0x0000000000000000ULL`.

## Risks / Trade-offs

- [Static 309-entry table adds ~2.5 KB read-only data to the tokenizer] ->
  Required to avoid exponentiation-by-squaring rounding/overflow and loops;
  single table of correctly rounded decimal literals, formatted with
  `clang-format`.
- [Digits beyond 17 significant digits are truncated, not rounded] -> The
  spec states this deterministic contract and pins exact expected doubles for
  every listed token; no `strtod` rounding is promised for arbitrary inputs.
- [Division-based negative scaling can differ from nearest binary64 by 1 ulp
  (e.g. `1e-307`)] -> Deterministic per the D3 procedure; the spec does not
  claim correctly-rounded conversion. Listed tokens are pinned by exact hex
  values verified in the spike.
- [`mantissa == 0` scaling could produce `0 * inf = NaN`] -> Short-circuit to
  `sign * 0.0` before any table lookup/scaling; scenarios assert signed zero
  for huge positive/negative exponents.
- [Fixed exponent saturation cap breaks long-scale cancellation] -> Saturate
  relative to `|scale| + 400` per D2; exact below the cap, provably
  infinity/zero above it; the two ~1 MB cancellation tokens are asserted to
  yield `1.0`.
- [Exponent digit accumulator overflow for long exponents] -> Relative
  saturation keeps `e <= 10 * cap + 9` while still scanning every digit once;
  cover with 37-digit and longer exponent cases and 1,000,001-zero
  cancellation cases.
- [Timing assertion could be flaky] -> Budget is 1000 ms, far below the old
  ~2.9 s (`-O2`) and slower (`-O0`) loop for the 2,000,000,000 exponent;
  timing covers both `1e2000000000` and `1e-2000000000` (positive and
  negative branches), and the 37-digit-exponent value assertions exercise the
  exponent saturation/overflow path independently (the timing budget catches
  the linear loop).
- [Signed zero/infinity checks need `<math.h>` which tests ban] -> Compare
  exact binary64 bit patterns by copying with `fun_memory_copy` into a
  `uint64_t` and comparing with the pinned constants (`+inf`
  `0x7ff0000000000000ULL`, `-inf` `0xfff0000000000000ULL`, `+0.0`
  `0x0000000000000000ULL`, `-0.0` `0x8000000000000000ULL`); do not use
  `1.0 / v < 0.0` for infinities.
- [New libc/libm or heap dependency in tokenizer.c] -> Task 1.2 requires
  source inspection on both platforms (no new includes, no libm/libc symbols,
  no allocation calls) as the primary check; `tests/json` scripts add no
  `-lm` (extra libm link check only on Linux, not on MinGW Windows); QA gate
  re-checks format/build-script/test-stdlib gates.
- [Existing streaming/exponent tests in `tests/json`] -> Conversion is only
  reached from the extractors after tokenization; existing tokenizer,
  streaming and `3.14`/`[1.0,1.0,0.0]` assertions must keep passing.

## Migration Plan

- Replace the conversion in `src/json/tokenizer.c`, update the comments in
  `include/fundamental/json/json.h`, add the new tests to
  `tests/json/test_json.c`, and add the existing timing arch unit to
  `tests/json/build-windows-amd64.bat` and `tests/json/build-linux-amd64.sh`
  in the same change; derive the table from the decimal literals
  `1e0`..`1e308` and format the file.
- Existing finite values in range keep their binary64 results for the listed
  contract; previously hanging/wrapping huge-exponent tokens now yield
  infinity or zero instead of a long loop or undefined conversion. No
  breaking API change.
- Rollback: confined to `json.h` comments, `tokenizer.c`, `test_json.c` and
  the two `tests/json` build scripts; no data migration, no dependency
  changes.
- Archive with `openspec archive json-double-exponent-bounds` after review,
  QA and security gates; QA owns the full platform/format/vendor matrix.
