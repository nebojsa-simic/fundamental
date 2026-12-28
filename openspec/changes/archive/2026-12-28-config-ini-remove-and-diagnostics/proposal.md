# Proposal: config-ini-remove-and-diagnostics

## Why

Issue #33: callers that manage `fun.ini` (such as the `fundamental-cli`
manifest) need to delete a key line, detect duplicate keys, and report malformed
or ignored lines with their line numbers. Today `fun_config_set_ini()` can only
write values, duplicate keys silently keep the first value, and malformed or
overlong lines are invisible to enumeration, so a caller cannot point a user at
`fun.ini:<line>: ...`.

## What Changes

- Add `fun_config_remove_ini(Config *config, String key)`:
  - Removes every line matching `key` using the same raw-line matching, key
    validation, byte/EOL preservation, atomic streaming replacement, error
    mapping and lazy-stream invalidation as `fun_config_set_ini()`.
  - Result `value` is `true` when at least one line was removed and `false`
    when no line matched; a no-match call is a byte-identical no-op that
    creates no temporary file and needs no directory write permission.
  - Each removed line loses its line ending too; an unterminated final line
    loses only its own bytes.
- Add a line-numbered INI scanner,
  `fun_config_for_each_ini_line(Config *config, FunConfigIniLineFn each,
  void *context)`:
  - Streams every physical line in file order with a 1-based line number.
  - Yields an ENTRY record (`key`, `value`, `line`, `duplicate`) for every
    parseable occurrence, including duplicates in file order instead of
    first-wins collapsing, or an IGNORED record (`line`, `reason`) for blank,
    comment, malformed, empty-key, overlong-key, overlong-value and
    overlong-line lines.
  - Returning `false` stops early successfully. It shares the reader's bounds,
    2 MiB cap, CRLF/NUL semantics, lazy open and absent-path handling, and does
    not mutate the lazy cache or sticky state.
- Add `fun_config_validate_ini(Config *config, FunConfigIniIssueFn each,
  void *context)`:
  - Convenience layer over the scanner that reports duplicate-key occurrences
    and problem ignored lines with 1-based line numbers so callers can format
    `fun.ini:<line>: ...`; blank and comment lines are not issues.
- Existing `fun_config_set_ini()` and `fun_config_for_each_ini()` contracts
  remain unchanged; no new error codes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config`: adds INI key-line removal, a line-numbered INI scanner, and an INI
  validation issue helper, and clarifies that duplicate-key diagnostics are
  opt-in while cascade reads stay first-wins and silent.

## Impact

- `include/fundamental/config/config.h`: new public types and functions plus
  contract documentation; no `Config` layout change and no new error codes.
- `src/config/iniParser.{h,c}`: shared line classification and record lexer
  with 1-based line numbers used by both the reader and the scanner.
- `src/config/config.c`: scanner and validation streaming pass, remove wrapper
  and lazy-stream invalidation.
- `src/config/iniWriter.{h,c}`: delete-line transform and shared key validation
  through the existing `FunIniWriterOps` seam.
- `tests/config`: removal, scanner, validation, parity and error-path tests.
- `.opencode/skills/fundamental-config.md`: document the new APIs.
- No new C source units, no build-script source-list changes, no arch-layer
  changes.
