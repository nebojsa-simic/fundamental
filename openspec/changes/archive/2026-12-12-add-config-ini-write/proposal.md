# Proposal

## Why

`fun` must change one dependency line inside a project's `fun.ini` when a
dependency is added, removed or re-pinned. Rewriting the file wholesale would
destroy hand-written comments and reorder build settings, so the config module
needs to persist a change to a single key while leaving every other byte of the
file untouched.

The module today is read-only: it loads the INI file into a buffer that the
parser then destroys in place, and it never remembers where the file came from.
Persisting a key therefore needs both a stored file location and a write path
that does not reuse the corrupted parse buffer.

## What Changes

- Add `fun_config_set_ini(Config *config, String key, String value)`:
  update the value of an existing key, or append a new `key = value` line when
  the key is absent. The result's `value` reports which happened (`true` =
  existing line updated, `false` = line appended); both are success.
- The last matching line is the one updated, because the parser resolves
  duplicate keys last-wins.
- Matching is exact after trimming, so `fundamental` never matches
  `fundamental_extra`. Indentation, spacing around `=`, trailing whitespace,
  duplicate earlier lines, comment lines and line endings survive a write.
- Appending uses the file's dominant line ending and adds exactly one line,
  adding a line terminator to an unterminated last line first if needed.
- Writing a value that already reads back identically is a no-op: success,
  `value == true`, file untouched.
- A value whose first and last characters are both `"` is written with an extra
  surrounding quote pair so it round-trips through the parser's quote stripping.
- Store the resolved INI path in `Config` so the write targets the file that was
  read; a missing file is reported as an error and is never created, and every
  failure detected before the platform write leaves the file byte-identical.
- Add platform primitives `fun_platform_write_text_file` and
  `fun_platform_get_file_size` to the config arch unit (Windows + Linux).
- Add error codes `ERROR_CODE_CONFIG_INI_NOT_FOUND` and
  `ERROR_CODE_CONFIG_INI_WRITE_FAILED`; reuse `ERROR_CODE_BUFFER_TOO_SMALL` when
  the file or the rewritten result does not fit the module's buffer, and
  `ERROR_CODE_CONFIG_PARSE_ERROR` for keys/values that cannot be represented
  (newlines, empty or whitespace-padded keys, a key containing `=`, a key
  starting with `;` or `#`, a value with leading/trailing space or tab).
- The in-memory INI snapshot is **not** refreshed by a write; callers reload
  with `fun_config_load()` to observe the new value. Read behaviour of every
  existing accessor is unchanged.

Deliberate deviation from the source issue: inline trailing comments are not
recognised by the INI dialect, so a `; comment` after a value is part of the
value token and is replaced together with it. Whole-line comments are
unaffected.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config`: adds the requirements that a single INI key can be persisted to the
  file the Config was loaded from, with byte-preserving line semantics,
  append-on-absent, no-op-on-identical, validated key/value encoding and
  distinguishable failure modes.

## Impact

- `include/fundamental/config/config.h` — new public function and `Config`
  fields for the INI path; documentation of the stale-snapshot contract.
- `include/fundamental/error/error.h` — two new error codes and their
  `ERROR_RESULT_*` constants.
- `src/config/config.c` — record the resolved INI path during load; implement
  `fun_config_set_ini`.
- `src/config/iniParser.c` — new line-scanning transform used by the write path
  (parser itself unchanged).
- `arch/config/windows-amd64/env.c`, `arch/config/linux-amd64/env.c` — file size
  query and binary-safe whole-file write.
- `tests/config` — new real-file tests using a fixture next to the test
  executable.
- `.opencode/skills/fundamental-config.md` — document the new setter.
- No new dependencies; no change to how or where the INI file is looked up.