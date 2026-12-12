# Spec Delta

## ADDED Requirements

### Requirement: Persist a Single INI Key

The config module SHALL provide `fun_config_set_ini(Config *config, String key, String value)` which persists a key/value pair to the INI file the Config was loaded from. When the key is present the value SHALL be replaced; when absent a line SHALL be appended. Both outcomes SHALL be success, and the result's `value` SHALL distinguish them: `true` when an existing value was updated, `false` when a line was appended.

#### Scenario: Update an existing key

- **WHEN** the INI file contains `fundamental = github:owner/repo@v1#sha256=aa`
- **AND** `fun_config_set_ini(config, "fundamental", "github:owner/repo@v2#sha256=bb")` is called
- **THEN** the call succeeds and its result value is `true`
- **AND** the file on disk contains `fundamental = github:owner/repo@v2#sha256=bb`

#### Scenario: Append an absent key

- **WHEN** the INI file has no line for `extra`
- **AND** `fun_config_set_ini(config, "extra", "value")` is called
- **THEN** the call succeeds and its result value is `false`
- **AND** the file gains exactly one line for `extra`

#### Scenario: Replace an empty value in place

- **WHEN** the INI file contains `k =` and no other formatting around the empty value
- **AND** `fun_config_set_ini(config, "k", "v")` is called
- **THEN** the line becomes `k =v`
- **AND** the value reads back as `v`

#### Scenario: Reject NULL arguments

- **WHEN** `fun_config_set_ini()` is called with a NULL `Config`
- **OR** with a NULL key
- **OR** with a NULL value
- **THEN** it returns `ERROR_CODE_NULL_POINTER`
- **AND** the INI file is unchanged

### Requirement: Exact Key Matching

A key SHALL match a line only when the line's key equals the requested key byte for byte after trimming the line's leading whitespace and the trailing whitespace of the key. A key that another key has as a prefix SHALL NOT match that other key. Because the reader resolves duplicate keys last-wins, the last matching line SHALL be the one updated.

#### Scenario: Prefix key is not matched

- **WHEN** the file contains `fundamental_extra = keep` and no line for `fundamental`
- **AND** `fun_config_set_ini(config, "fundamental", "v2")` is called
- **THEN** the `fundamental_extra` line is unchanged
- **AND** a new `fundamental` line is appended

#### Scenario: Only the effective duplicate is updated

- **WHEN** the file contains `k = 1` followed later by `k = 2`
- **AND** `fun_config_set_ini(config, "k", "9")` is called
- **THEN** the later line becomes `k = 9`
- **AND** the earlier `k = 1` line remains byte-identical

#### Scenario: Keys are case-sensitive

- **WHEN** the file contains `Host = localhost` and no line for `host`
- **AND** `fun_config_set_ini(config, "host", "remote")` is called
- **THEN** `Host = localhost` is unchanged
- **AND** a new `host` line is appended

### Requirement: Lines Without a Separator Are Never Matched

A line that contains no `=` SHALL NOT be treated as a key line, matching the reader's behaviour of ignoring malformed lines. An indented comment line SHALL NOT be matched either.

#### Scenario: Malformed line equal to the key

- **WHEN** the file contains the line `fundamental` with no `=` and no other line for that key
- **AND** `fun_config_set_ini(config, "fundamental", "v2")` is called
- **THEN** the malformed line is byte-identical
- **AND** a new `fundamental = v2` line is appended

#### Scenario: Indented comment

- **WHEN** the file contains `   ; fundamental = old`
- **AND** `fun_config_set_ini(config, "fundamental", "v2")` is called
- **THEN** the comment line is byte-identical
- **AND** a new `fundamental = v2` line is appended

### Requirement: Byte Preservation Outside the Changed Value

A write SHALL change only the value token of the matched line. Leading indentation, spacing around `=`, trailing whitespace, all comment lines, all unrelated key lines, blank lines, the order of lines and every line ending SHALL remain byte-identical. When the old and new value tokens have the same length, the file SHALL have the same length and differ only inside that token.

#### Scenario: Only one line differs in a mixed file

- **WHEN** a file with mixed CRLF and LF endings, comment lines and unrelated keys is updated once with a value of the same length as the one it replaces
- **THEN** exactly one line differs from the original
- **AND** every other byte equals the original byte at the same position

#### Scenario: Formatting around the value is kept

- **WHEN** the file contains `   port\t =  8080   ` and the value is set to `9090`
- **THEN** the line becomes `   port\t =  9090   `
- **AND** the leading indentation, spacing around `=` and trailing spaces are unchanged

#### Scenario: Whole-line comments are untouched

- **WHEN** the file contains `; keep me` and `# and me` lines
- **THEN** both lines are byte-identical after any write

#### Scenario: Bytes after a NUL are preserved

- **WHEN** the file text contains a NUL byte followed by further bytes
- **AND** a key that appears before the NUL is written
- **THEN** the bytes after the NUL are unchanged
- **AND** only the value token before the NUL changes

### Requirement: Trailing Inline Comment Is Value Text

The INI dialect has no inline comments, so text after a value on the same line is part of the value token. A write SHALL replace that text together with the value.

#### Scenario: Comment after a value is replaced

- **WHEN** the file contains `mode = fast ; keep this note`
- **AND** `fun_config_set_ini(config, "mode", "slow")` is called
- **THEN** the line becomes `mode = slow`
- **AND** no other line changes

### Requirement: Append Format and Line Ending

An appended line SHALL be written as `key = value` followed by the file's dominant line ending, which SHALL be CRLF when the file contains at least as many CRLF endings as LF-only endings and at least one line ending, and LF otherwise or when the file contains no line ending. If the file's last line has no terminator, one line ending SHALL be added before the new line. An append SHALL add exactly one line; terminating an unterminated last line is not an added line.

#### Scenario: Dominant CRLF is used

- **WHEN** the file uses CRLF for three of its five line endings
- **AND** an absent key is appended
- **THEN** the new line ends with CRLF
- **AND** the file contains exactly one more line than before

#### Scenario: LF file keeps LF

- **WHEN** the file uses only LF line endings
- **THEN** an appended line ends with LF

#### Scenario: Unterminated last line

- **WHEN** the file's last line has no line ending
- **AND** an absent key is appended
- **THEN** a line ending is added to the previous last line
- **AND** the new line is the only added line

#### Scenario: Appending to an empty file

- **WHEN** the INI file exists but is empty
- **AND** a key is set
- **THEN** the file contains one `key = value` line terminated by LF

#### Scenario: Appending does not override higher-priority sources

- **WHEN** the key exists only through `--config:key=value` or `APPNAME_KEY`
- **AND** the key is absent from the INI file
- **THEN** the line is appended to the INI file
- **AND** the in-memory cascade still returns the command-line or environment value

### Requirement: Idempotent Write

When the requested value already reads back identically from the matched line, the call SHALL succeed without modifying the file. Value equality SHALL be judged by the reader's semantics: surrounding spaces and tabs are trimmed and one pair of surrounding double quotes is removed.

#### Scenario: Same value is a no-op

- **WHEN** the file contains `mode = fast` and the value `fast` is set again
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical

#### Scenario: Quoted value is not needlessly rewritten

- **WHEN** the file contains `title = "My App"` and the value `My App` is set
- **THEN** the file is byte-identical, keeping the quotes

#### Scenario: Same text under another key still appends

- **WHEN** the key is not present in any line
- **THEN** the value is appended even if the same text appears on another key

### Requirement: Value Round-Trip

The value written SHALL read back through the INI parser as the value supplied by the caller. Values containing `=`, internal spaces, and an empty value SHALL round-trip. A value whose first and last characters are both `"` SHALL be written with one additional surrounding quote pair so that the parser's quote stripping yields the caller's value. Value text is written verbatim; quoting is not added for ordinary values because the parser preserves internal spaces.

#### Scenario: Value containing equals sign

- **WHEN** the value `CFLAGS = -DFOO=1` is set for key `tail`
- **THEN** the value reads back as `CFLAGS = -DFOO=1`

#### Scenario: Value with internal spaces

- **WHEN** the value `My Application` is set
- **THEN** the value reads back as `My Application`

#### Scenario: Empty value

- **WHEN** the empty string is set as the value
- **THEN** the key exists with an empty value on reload

#### Scenario: Quote-wrapped value

- **WHEN** the value `"hi"` is set
- **THEN** the file holds `""hi""` for that line
- **AND** the value reads back as `"hi"`

#### Scenario: Values the dialect cannot represent are rejected

- **WHEN** the value begins with a space or tab
- **OR** ends with a space or tab
- **OR** contains a CR or LF
- **THEN** the call returns `ERROR_CODE_CONFIG_PARSE_ERROR`
- **AND** the file is byte-identical

### Requirement: Key Validation

A key that cannot be represented by the dialect SHALL be rejected with `ERROR_CODE_CONFIG_PARSE_ERROR` and the file SHALL be byte-identical: an empty key, an all-whitespace key, a key with a leading or trailing space or tab, a key containing `=`, a key containing CR or LF, and a key beginning with `;` or `#`.

#### Scenario: Key with surrounding whitespace is rejected

- **WHEN** `fun_config_set_ini()` is called with the key `" k"` or `"k "` or `"  "`
- **THEN** it returns `ERROR_CODE_CONFIG_PARSE_ERROR`
- **AND** no line is appended

#### Scenario: Key with a separator is rejected

- **WHEN** the key contains `=`
- **THEN** it returns `ERROR_CODE_CONFIG_PARSE_ERROR`
- **AND** the file is byte-identical

#### Scenario: Key with a tab or line ending is rejected

- **WHEN** the key is `"\tk"`, `"k\t"`, `"k\r"` or `"k\n"`
- **THEN** it returns `ERROR_CODE_CONFIG_PARSE_ERROR`
- **AND** no line is appended

#### Scenario: Key beginning with a comment marker is rejected

- **WHEN** the key begins with `;` or `#`
- **THEN** it returns `ERROR_CODE_CONFIG_PARSE_ERROR`
- **AND** the file is byte-identical

### Requirement: Distinguishable Write Failures

A failed write SHALL be reported with a non-zero code that distinguishes a missing or unreadable INI file, a file or result that does not fit the module's buffer, and a write-time failure of the size query or the platform write. The module SHALL NOT create an INI file that does not exist, and every failure detected before the platform write SHALL leave the file byte-identical.

#### Scenario: No INI file was loaded

- **WHEN** no INI file was readable when the Config was loaded
- **AND** `fun_config_set_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created

#### Scenario: File removed after load

- **WHEN** the INI file was loaded and is then deleted before the write
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created

#### Scenario: File removed between the read and the platform write

- **WHEN** the INI file disappears after the module's fresh read but before the platform write opens it
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created

#### Scenario: File larger than the module buffer

- **WHEN** the INI file is larger than the module's INI buffer size
- **THEN** the call returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** the file is byte-identical

#### Scenario: Result would exceed the module buffer

- **WHEN** the rewritten file would be larger than the module's INI buffer size, for example because the new value is very long
- **THEN** the call returns `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** the file is byte-identical

#### Scenario: Size query fails for another reason

- **WHEN** the platform size query fails for a reason other than a missing file
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the file is untouched

#### Scenario: Platform write failure

- **WHEN** the platform write reports a failure after the file was opened
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the file may be left partially written, because atomic replacement is out of scope

### Requirement: Stale In-Memory Snapshot After Write

A successful write SHALL NOT change values already loaded into the Config. Accessors SHALL keep returning the pre-write INI values until the caller loads the configuration again.

#### Scenario: Read still returns the old value

- **WHEN** `fundamental` is loaded as `v1`
- **AND** a write changes it to `v2`
- **THEN** `fun_config_get_string(config, "fundamental")` still returns `v1`
- **AND** after a new load it returns `v2`

#### Scenario: Other accessors are unaffected

- **WHEN** any key is written successfully
- **THEN** `fun_config_has()`, `fun_config_get_int()`, `fun_config_get_bool()` and
  `fun_config_for_each_ini()` behave exactly as before the write