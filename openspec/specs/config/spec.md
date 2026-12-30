# Config Module Specification

## Purpose
Config module provides unified configuration management with cascading sources (command-line, environment, INI file) and type-safe accessors for CLI applications built without stdlib dependencies.

## Requirements

### Requirement: Command-Line Argument Parsing
The config module SHALL parse command-line arguments with --config: prefix for configuration values.

#### Scenario: Parse --config:key=value argument
- **WHEN** application is invoked with --config:database.host=localhost
- **THEN** key "database.host" has value "localhost" from CLI source
- **AND** CLI value takes highest priority in cascade

#### Scenario: Parse multiple --config arguments
- **WHEN** application has --config:key1=value1 --config:key2=value2
- **THEN** both keys are available in configuration
- **AND** later arguments override earlier arguments for same key

#### Scenario: Handle --config with special characters in value
- **WHEN** argument is --config:connection.string="host=db;port=5432"
- **THEN** value includes all characters after equals sign
- **AND** quoted values preserve internal spaces and semicolons

### Requirement: Environment Variable Access

The config module SHALL read environment variables with an APPNAME_ prefix using
platform-specific implementations. The prefix SHALL be built from the app name by
uppercasing it and turning every character not in `[A-Za-z0-9]` into an
underscore, before appending the transformed key.

#### Scenario: Read environment variable

- **WHEN** MYAPP_DATABASE_HOST environment variable is set to "production.db"
- **AND** fun_config_get_string is called with key "database.host"
- **THEN** value "production.db" is returned from environment source
- **AND** key is transformed: uppercase and dots become underscores

#### Scenario: Environment variable key transformation

- **WHEN** config key is "database.host" and app_name is "myapp"
- **THEN** environment variable searched is MYAPP_DATABASE_HOST
- **AND** dots in key become underscores in env var name

#### Scenario: Missing environment variable

- **WHEN** MYAPP_DATABASE_HOST is not set
- **AND** fun_config_get_string is called with key "database.host"
- **THEN** function continues cascade to next source (INI file)

#### Scenario: Sanitised app-name prefix

- **WHEN** app_name is "fundamental-cli" and key is "database.host"
- **THEN** environment variable searched is FUNDAMENTAL_CLI_DATABASE_HOST
- **AND** the hyphen in the app name becomes an underscore

### Requirement: INI File Parsing

The config module SHALL parse INI files with flat key=value format from executable directory.

#### Scenario: Parse INI file successfully

- **WHEN** myapp.ini exists in executable directory with content "database.host=localhost"
- **AND** a Config is initialized for app name "myapp"
- **THEN** key "database.host" has value "localhost" from INI source
- **AND** INI file uses lowest priority in cascade

#### Scenario: INI file not found

- **WHEN** myapp.ini does not exist
- **AND** a Config is initialized for app name "myapp"
- **THEN** initialization succeeds with empty INI source
- **AND** configuration can still come from CLI or environment

#### Scenario: Parse INI with comments

- **WHEN** INI file contains "; this is a comment" lines
- **THEN** comment lines are ignored during parsing

#### Scenario: Parse INI with whitespace

- **WHEN** INI file contains "database.host = localhost " with spaces around equals
- **THEN** key is "database.host" and value is "localhost" (trimmed)

#### Scenario: Parse INI with quoted values

- **WHEN** INI file contains 'app.name="My Application"'
- **THEN** value is "My Application" without quotes

### Requirement: Cascade Priority
The config module SHALL resolve configuration values with strict priority: CLI > Environment > INI.

#### Scenario: CLI overrides environment and INI
- **WHEN** --config:database.host=cli_value is provided
- **AND** MYAPP_DATABASE_HOST=env_value is set
- **AND** INI has database.host=ini_value
- **THEN** fun_config_get_string returns "cli_value"

#### Scenario: Environment overrides INI
- **WHEN** MYAPP_DATABASE_HOST=env_value is set
- **AND** INI has database.host=ini_value
- **AND** no CLI argument provided
- **THEN** fun_config_get_string returns "env_value"

#### Scenario: INI used when CLI and env not set
- **WHEN** no --config:database.host argument
- **AND** MYAPP_DATABASE_HOST not set
- **AND** INI has database.host=ini_value
- **THEN** fun_config_get_string returns "ini_value"

### Requirement: Get String Value
The config module SHALL provide function to retrieve string configuration values.

#### Scenario: Get existing string value
- **WHEN** fun_config_get_string(config, "database.host") is called
- **AND** key exists in any source
- **THEN** StringResult.value contains the string value
- **AND** StringResult.error indicates SUCCESS

#### Scenario: Get missing string value
- **WHEN** fun_config_get_string(config, "nonexistent.key") is called
- **AND** key does not exist in any source
- **THEN** StringResult.error indicates KEY_NOT_FOUND

### Requirement: Get Integer Value
The config module SHALL provide function to retrieve int64 configuration values.

#### Scenario: Get existing integer value
- **WHEN** fun_config_get_int(config, "database.port") is called
- **AND** key exists with value "5432"
- **THEN** IntResult.value contains 5432
- **AND** IntResult.error indicates SUCCESS

#### Scenario: Get invalid integer value
- **WHEN** fun_config_get_int(config, "database.port") is called
- **AND** key exists with non-numeric value "not_a_number"
- **THEN** IntResult.error indicates PARSE_ERROR

### Requirement: Get Boolean Value
The config module SHALL provide function to retrieve boolean configuration values.

#### Scenario: Get true boolean value
- **WHEN** fun_config_get_bool(config, "debug.enabled") is called
- **AND** key exists with value "true" or "1" or "yes"
- **THEN** BoolResult.value contains true
- **AND** BoolResult.error indicates SUCCESS

#### Scenario: Get false boolean value
- **WHEN** fun_config_get_bool(config, "debug.enabled") is called
- **AND** key exists with value "false" or "0" or "no"
- **THEN** BoolResult.value contains false
- **AND** BoolResult.error indicates SUCCESS

#### Scenario: Get invalid boolean value
- **WHEN** fun_config_get_bool(config, "debug.enabled") is called
- **AND** key exists with value "maybe"
- **THEN** BoolResult.error indicates PARSE_ERROR

### Requirement: Get With Default Value
The config module SHALL provide ergonomic functions to retrieve values with fallback defaults.

#### Scenario: Get string with default
- **WHEN** fun_config_get_string_or_default(config, "app.theme", "default") is called
- **AND** key does not exist
- **THEN** function returns "default"
- **AND** no error is returned

#### Scenario: Get int with default
- **WHEN** fun_config_get_int_or_default(config, "server.port", 8080) is called
- **AND** key does not exist
- **THEN** function returns 8080
- **AND** no error is returned

#### Scenario: Get bool with default
- **WHEN** fun_config_get_bool_or_default(config, "debug.enabled", false) is called
- **AND** key does not exist
- **THEN** function returns false
- **AND** no error is returned

#### Scenario: Get existing value ignores default
- **WHEN** fun_config_get_int_or_default(config, "server.port", 8080) is called
- **AND** key exists with value 5432
- **THEN** function returns 5432 (default is ignored)

### Requirement: Check Key Existence
The config module SHALL provide function to check if a key exists in any source without retrieving value.

#### Scenario: Check existing key
- **WHEN** fun_config_has(config, "database.host") is called
- **AND** key exists in any source
- **THEN** function returns true
- **AND** no error is returned

#### Scenario: Check missing key
- **WHEN** fun_config_has(config, "nonexistent.key") is called
- **AND** key does not exist in any source
- **THEN** function returns false
- **AND** no error is returned

### Requirement: Config Destroy

`fun_config_destroy()` SHALL close any open lazy INI handle and free config
resources. On close error it SHALL report the error: if `FileHandle.is_open`
remains true it releases non-stream resources (maps, retired buffers, path)
and keeps `Config.ini_stream` with the open handle for retry; if close reset
the handle closed it frees the stream and all resources with no retry. NULL is
a no-op returning success. Re-initialisation means destroy-then-init or a fresh
Config; never init a live Config.

#### Scenario: Destroy valid config

- **WHEN** fun_config_destroy(config) is called with valid config
- **THEN** all internal memory is freed
- **AND** INI file contents are released
- **AND** function returns SUCCESS

#### Scenario: Destroy NULL config

- **WHEN** fun_config_destroy is called with NULL config
- **THEN** the call is a no-op and returns success

#### Scenario: Destroy closes the lazy INI handle

- **WHEN** a lazy lookup opened the INI handle and `fun_config_destroy()` is called
- **THEN** the handle is closed and the lazy stream state is freed
- **AND** the function returns success

#### Scenario: Destroy releases retired INI allocations

- **WHEN** an in-place modification reset retired earlier INI entry buffers
  before `fun_config_destroy()`
- **THEN** every retired buffer is freed
- **AND** the function returns success

#### Scenario: Destroy close failure with handle still open keeps stream for retry

- **WHEN** closing the open lazy INI handle fails during `fun_config_destroy()`
  and `FileHandle.is_open` remains true
- **THEN** the returned result carries the close error
- **AND** maps, retired buffers and the path are still released
- **AND** `Config.ini_stream` remains with the open handle
- **AND** a later `fun_config_destroy()` that closes the handle successfully
  frees the stream state and returns success

#### Scenario: Destroy close failure after handle reset frees everything

- **WHEN** closing the open lazy INI handle fails during `fun_config_destroy()`
  and the close reset the handle (`FileHandle.is_open` false)
- **THEN** the returned result carries the close error
- **AND** maps, retired buffers, path and stream state are freed with
  `Config.ini_stream` NULL
- **AND** a later `fun_config_destroy()` returns success without retrying close
  on a closed handle

### Requirement: INI File Location
The config module SHALL locate INI file in the same directory as the executable.

#### Scenario: Find INI in executable directory
- **WHEN** executable is at /usr/bin/myapp
- **AND** INI file is at /usr/bin/myapp.ini
- **THEN** INI file is found and loaded

#### Scenario: Handle missing INI gracefully
- **WHEN** executable is at /usr/bin/myapp
- **AND** myapp.ini does not exist
- **THEN** load succeeds with empty INI source
- **AND** no error is returned

### Requirement: Type-Safe Access
The config module SHALL provide compile-time type safety through separate getter functions.

#### Scenario: Type-safe string access
- **WHEN** fun_config_get_string is called
- **THEN** return type is StringResult (not int or bool)
- **AND** type mismatch is caught at compile time

#### Scenario: Type-safe int access
- **WHEN** fun_config_get_int is called
- **THEN** return type is IntResult (not String or bool)
- **AND** type mismatch is caught at compile time

#### Scenario: Type-safe bool access
- **WHEN** fun_config_get_bool is called
- **THEN** return type is BoolResult (not String or int)
- **AND** type mismatch is caught at compile time

### Requirement: Cross-Platform Consistency
The config module SHALL resolve configuration identically across all supported platforms: the same cascade priority, the same keys, and the same values, with no platform-specific truncation or fallback capacity. How a platform obtains the process environment SHALL NOT change caller-visible results.

#### Scenario: Same cascade behavior on Windows and Linux
- **WHEN** same configuration is provided via CLI, env, and INI
- **AND** application runs on Windows
- **AND** application runs on Linux
- **THEN** cascade priority produces identical results on both platforms

#### Scenario: Platform-specific environment access
- **WHEN** environment variable is accessed
- **THEN** Windows reads it through `GetEnvironmentVariableA()` when no startup environment vector was captured
- **AND** Linux reads the startup environment vector when one was captured, otherwise `/proc/self/environ`
- **AND** the caller sees the same key and value on both platforms

#### Scenario: Known deviation for blocks beyond the Linux fallback capacity
- **WHEN** the Linux fallback is in use and the process environment block is larger than 64 KiB
- **THEN** lookups of entries past or crossing 64 KiB produce the same keys and values as Windows
- **AND** no such platform divergence remains

#### Scenario: Known deviation for values longer than the caller's buffer
- **WHEN** both platforms resolve a value longer than the initial 1024-byte lookup buffer
- **THEN** both platforms return the same complete value
- **AND** no caller-buffer truncation or not-found divergence remains

### Requirement: Enumerate INI Keys

The config module SHALL provide `fun_config_for_each_ini()` to visit every
key/value pair loaded from the INI file. Command-line and environment values
SHALL NOT be visited. Iteration order is unspecified. The visitor SHALL receive
the pair's key and value plus the caller's `context` pointer, forwarded
unchanged. Returning `false` from the visitor SHALL stop the walk early, and
stopping early SHALL NOT be an error.

#### Scenario: Visit keys from a mixed INI file

- **WHEN** the INI file contains comments, blank lines, a quoted value, a
  `key=value` line without spaces, a malformed line, a line with an empty key,
  and a duplicate key
- **THEN** exactly the parsed key/value pairs are visited, with quotes removed
- **AND** a duplicate key is visited once with its first value
- **AND** comments, blank lines, malformed lines and empty-key lines are absent

#### Scenario: Exclude command-line and environment values

- **WHEN** a key is supplied only through `--config:key=value`
- **OR** only through an `APPNAME_KEY` environment variable
- **THEN** the walk does not visit that key

#### Scenario: INI pair survives a command-line override

- **WHEN** a key exists in the INI file and is also overridden with
  `--config:key=value`
- **THEN** the walk visits the INI pair with the INI value
- **AND** `fun_config_get_string()` still returns the higher-priority CLI value

#### Scenario: Stop iteration early

- **WHEN** the visitor returns `false` for a pair
- **THEN** no further pairs are visited
- **AND** the function returns success

#### Scenario: Visitor context is forwarded

- **WHEN** `fun_config_for_each_ini()` is called with a non-NULL context pointer
  or with NULL
- **THEN** every visitor invocation receives exactly that pointer value
  (including NULL)

### Requirement: Enumeration Result and Lifetime

`fun_config_for_each_ini()` SHALL report the number of pairs visited, including
the pair on which the visitor returned `false`. A NULL `Config` or NULL visitor
SHALL return `ERROR_CODE_NULL_POINTER`. A config without an INI file SHALL
complete successfully with zero pairs visited. Keys and values passed to the
visitor SHALL remain valid until `fun_config_destroy()`, and the public header
SHALL document that callers must copy them to keep them longer.

#### Scenario: Count all visited pairs

- **WHEN** the visitor returns `true` for every pair
- **THEN** the returned count equals the number of pairs visited

#### Scenario: Count includes the stopping pair

- **WHEN** the visitor returns `false` for a pair
- **THEN** the returned count includes that pair

#### Scenario: Reject NULL arguments

- **WHEN** `fun_config_for_each_ini()` is called with a NULL `Config`
- **OR** with a NULL visitor
- **THEN** the function returns `ERROR_CODE_NULL_POINTER`

#### Scenario: Config without an INI file

- **WHEN** no INI file exists for the application
- **THEN** the walk completes successfully and visits no pairs

#### Scenario: INI file with no valid pairs

- **WHEN** the INI file exists but contains only comments and blank lines
- **THEN** the walk completes successfully and visits no pairs

### Requirement: Persist a Single INI Key

`fun_config_set_ini(Config *config, String key, String value)` SHALL persist a key/value pair to the Config's INI file. Every matching line SHALL have its value replaced unless its raw value token already matches the requested value (trim/unquote comparison); when no line matches, a line SHALL be appended. Both outcomes SHALL succeed and result `value` SHALL be `true` when one or more matching lines existed (including an all-equal no-op), `false` when appended.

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

A write SHALL change only the value token of each matched line. Leading indentation, spacing around `=`, trailing whitespace, all comment lines, all unrelated key lines, blank lines, the order of lines and every line ending SHALL remain byte-identical. When every old and new value token has the same length, the file SHALL keep its length and differ only inside those tokens.

#### Scenario: Only one line differs in a mixed file

- **WHEN** a file with mixed CRLF and LF endings, comment lines and unrelated keys is updated once with a value of the same length as the one it replaces
- **THEN** exactly one line differs from the original
- **AND** every other byte equals the original byte at the same position

#### Scenario: Formatting around the value is kept

- **WHEN** the file contains `   port\t =  8080   ` and the value is set to `9090`
- **THEN** the line becomes `   port\t =  9090   `
- **AND** the leading indentation, spacing around `=` and trailing spaces are unchanged

#### Scenario: Every duplicate keeps its own formatting

- **WHEN** the file contains `k = 1` and `  k\t=\t2 ` and the value is set to `9`
- **THEN** the lines become `k = 9` and `  k\t=\t9 `
- **AND** the leading indentation, spacing around `=` and trailing space are unchanged on each line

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

When every matching line already matches, the call SHALL succeed without modifying the file, creating a temporary file or replacing it. Value equality SHALL use raw value-token comparison: surrounding spaces and tabs are trimmed and one pair of surrounding double quotes is removed, for every matched line including raw-matched lines the reader cannot parse (overlong key, value or line). When only some matching lines differ, only those value tokens SHALL be rewritten.

#### Scenario: Same value is a no-op

- **WHEN** the file contains `mode = fast` and the value `fast` is set again
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical

#### Scenario: Quoted value is not needlessly rewritten

- **WHEN** the file contains `title = "My App"` and the value `My App` is set
- **THEN** the file is byte-identical, keeping the quotes

#### Scenario: Mixed duplicate lines rewrite only the differing ones

- **WHEN** the file contains `k = fast` and `k = slow` and the value `fast` is set
- **THEN** the first line stays byte-identical as `k = fast`
- **AND** the second line becomes `k = fast`

#### Scenario: No-op does not require directory write access

- **WHEN** every matching line already reads back identically
- **AND** the target's directory does not allow creating files
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical

#### Scenario: Same text under another key still appends

- **WHEN** the key is not present in any line
- **THEN** the value is appended even if the same text appears on another key

#### Scenario: Identical raw-matched line is a no-op

- **WHEN** the file contains an overlong-key line whose raw value token reads back as the requested value under trim/unquote comparison
- **AND** the same key is set to that value
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical and no temporary file is created

### Requirement: Value Round-Trip

The written value SHALL read back through the INI parser as supplied when the line fits the reader entry bounds (`CONFIG_INI_KEY_MAX`, `CONFIG_INI_VALUE_MAX`, `CONFIG_INI_LINE_MAX`). Values containing `=`, internal spaces, and an empty value SHALL round-trip. A value starting and ending with `"` SHALL get one extra quote pair so quote stripping yields the caller's value; ordinary values are written verbatim. Overlong raw lines follow Write Matching Uses Raw Line Rules.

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

A failed write SHALL report a non-zero code: `ERROR_CODE_CONFIG_INI_NOT_FOUND` for a missing INI file or symbolic link, and `ERROR_CODE_CONFIG_INI_WRITE_FAILED` for a non-regular target or a failure of reading, temporary-file creation, streaming, flushing, replacement or durability. The module SHALL NOT create an INI file that does not exist, every failure before replacement SHALL leave the target byte-identical, and no file or result size SHALL produce a size-cap error.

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

- **WHEN** the INI file disappears after the source open/scan/transform passes begin but before the platform replacement, including between passes or immediately before replacement
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created
- **AND** no temporary file remains

#### Scenario: File larger than the module buffer

- **WHEN** an INI file larger than the former 64 KiB module buffer is updated with a new value for a matching key
- **THEN** the call succeeds with result value `true` and no size-cap error
- **AND** the rewritten file remains larger than 64 KiB and keeps its original length when the old and new value tokens have the same length

#### Scenario: Result would exceed the module buffer

- **WHEN** an INI file just under 64 KiB gains an appended key and the rewritten result is larger than the former 64 KiB module buffer
- **THEN** the call succeeds with result value `false` and no size-cap error
- **AND** the new line is present and the file is larger than 64 KiB

#### Scenario: Size query fails for another reason

- **WHEN** a pre-write target read or no-follow classification fails for a reason other than a missing path or symbolic link
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is untouched
- **AND** no temporary file remains

#### Scenario: Platform write failure

- **WHEN** streaming, flushing or the platform replacement reports a failure after the temporary file was opened
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical
- **AND** the temporary file is removed

### Requirement: Stale In-Memory Snapshot After Write

A successful `fun_config_set_ini()` SHALL NOT change values already reported
from the cache. Cached values stay stale until re-initialisation: an
incomplete stream reopens the post-write file on the next miss, a complete or
absent cache stays complete, and with no stream yet the first lookup reads the
post-write file. Failed writes change nothing. Success closes the handle (see
`INI Stream Invalidation After set_ini`), so later in-place changes are
undetected until reopen/re-init.

#### Scenario: Read still returns the old value

- **WHEN** the INI file has `fundamental = v1` and a getter or drain cached that
  pair before the write
- **AND** a write changes it to `v2`
- **THEN** `fun_config_get_string(config, "fundamental")` still returns `v1`
- **AND** after destroy-and-re-init it returns `v2`

#### Scenario: No-stream write is read on the first lookup

- **WHEN** `fun_config_init()` completes without any INI-consulting accessor
- **AND** `fun_config_set_ini(config, "k", "written")` succeeds
- **THEN** the first INI-consulting lookup reads the post-write file and
  returns `written` with no old cached value

#### Scenario: Other accessors are unaffected

- **WHEN** any key is written successfully while the cache had reached complete
  state (EOF, byte-cap or absence)
- **THEN** immediate reported values from `fun_config_has()`,
  `fun_config_get_int()`, `fun_config_get_bool()` and
  `fun_config_for_each_ini()` for the old snapshot behave as before the write

#### Scenario: Incomplete cache keeps cached pairs stale and reopens the post-write file

- **WHEN** `first = one` precedes a gap larger than a 4 KiB read chunk and
  `second = two` follows it, and a getter for `first` stopped the pump before
  `second`
- **AND** `fun_config_set_ini(config, "second", "changed")` succeeds
- **THEN** `fun_config_get_string(config, "first")` still returns `one`
- **AND** `fun_config_get_string(config, "second")` returns `changed`

#### Scenario: Complete cache stays stale after a write

- **WHEN** the INI file contains `first = one`, a gap larger than 4 KiB, then
  `second = two`, and `fun_config_has()` or `fun_config_for_each_ini()` drained
  it to EOF
- **AND** `fun_config_set_ini(config, "second", "changed")` succeeds
- **THEN** `fun_config_get_string(config, "second")` still returns `two`

#### Scenario: Absence-complete snapshot stays stale after a write

- **WHEN** the first INI-consulting accessor finds the INI path missing, leaving
  a complete absent cache with zero pairs
- **AND** the file is created externally with `present = yes`
- **AND** `fun_config_set_ini(config, "present", "written")` succeeds
- **THEN** `fun_config_get_string(config, "present")` still reports
  `ERROR_CODE_CONFIG_KEY_NOT_FOUND`
- **AND** after destroy-and-re-init it returns `written`

#### Scenario: Post-write in-place change is not detected while handle is closed

- **WHEN** a complete cache was reported before a successful write, so the
  write closed the lazy handle
- **AND** the file is then rewritten externally in place
- **THEN** accessors keep reporting the old cached values without a guard error
- **AND** destroy-and-re-init reads the rewritten file

### Requirement: Environment Fallback Memory Safety
When no startup environment vector has been captured (`fun_arch_set_envp(NULL)`), the Linux lookup SHALL stream `/proc/self/environ` until the matched entry terminates or EOF through a fixed-size chunk buffer using raw syscalls only. It SHALL NOT cap the block size or truncate a value, and SHALL never write outside the caller-provided output buffer for any block size.

#### Scenario: Environment block at the fallback capacity
- **WHEN** the process environment block is 64 KiB or larger
- **AND** `fun_arch_set_envp(NULL)` is in effect
- **AND** the lookup resolves a variable declared inside the block
- **THEN** the lookup succeeds and returns that variable's complete value
- **AND** no byte outside the caller-provided output buffer is written

#### Scenario: Entry and value cross chunk boundaries
- **WHEN** chunk reads split a variable's name, `=` separator, value or terminating NUL
- **AND** `fun_arch_set_envp(NULL)` is in effect
- **THEN** the lookup completes with the matched entry's result
- **AND** no byte outside the caller-provided output buffer is written

#### Scenario: Small environment blocks are unaffected
- **WHEN** the process environment block is smaller than 64 KiB and contains exactly `MYAPP_EXAMPLE=example`
- **AND** `fun_arch_set_envp(NULL)` is in effect
- **THEN** the lookup succeeds and returns `example`
- **AND** a lookup for a name absent from the block reports not found

#### Scenario: Fallback read failure is reported
- **WHEN** the fallback environment reader reports an open or read failure
- **THEN** the lookup reports a platform error rather than reporting not found

### Requirement: INI Target Must Be a Regular File

Config INI reads and writes SHALL operate only on regular files reached without following a symbolic link. A symbolic link, directory, FIFO, socket or device at the INI path SHALL be treated as absent for reads and as a write failure for writes, SHALL never block, and SHALL NOT be written through, replaced or unlinked at open or at the pre-replacement no-follow classification. A concurrent swap between that classification and replacement is a narrow race outside this guarantee.

#### Scenario: Symlinked INI is ignored

- **WHEN** `{executable_dir}/{app_name}.ini` is a symbolic link to a readable file
- **AND** a config is loaded
- **THEN** the linked file's content is not parsed
- **AND** `fun_config_set_ini()` does not write through the link
- **AND** the symbolic link and its destination remain unchanged

#### Scenario: Non-regular INI does not block

- **WHEN** the INI path is a FIFO with no reader
- **AND** a config is loaded or `fun_config_set_ini()` is called
- **THEN** the call returns without blocking
- **AND** the load treats the INI source as absent
- **AND** the write reports a write failure without replacing or removing the FIFO

#### Scenario: Size query rejects a directory

- **WHEN** the INI path resolves to a directory
- **AND** `fun_config_set_ini()` classifies the path
- **THEN** it reports `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the directory is not replaced or removed

#### Scenario: Target swapped for a symbolic link before replacement

- **WHEN** a regular INI file is loaded and read and the path is then replaced by a symbolic link before the pre-replacement classification
- **THEN** `fun_config_set_ini()` returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** the symbolic link and its destination remain unchanged
- **AND** no temporary file remains

#### Scenario: Target swapped for a non-regular path before replacement

- **WHEN** a regular INI file is loaded and read and the path is then replaced by a directory or FIFO before the pre-replacement classification
- **THEN** `fun_config_set_ini()` returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** that path is not replaced or removed
- **AND** no temporary file remains

### Requirement: Empty Environment Variable Is Present
An environment variable that exists with an empty value SHALL be reported
as found with an empty value on every platform, so it can override a
lower-priority INI value.

#### Scenario: Empty variable overrides INI
- **WHEN** the process environment contains `MYAPP_KEY=` with an empty value
- **AND** the INI file contains `key = from-ini`
- **THEN** `fun_config_get_string(config, "key")` returns an empty string
- **AND** not the INI value

#### Scenario: Absent variable still falls through
- **WHEN** the environment variable for a key does not exist at all
- **THEN** the lookup falls through to the INI source as before

### Requirement: Configuration Initialization

The config module SHALL provide an async entrypoint that initialises a
caller-owned `Config` from the command line, environment and INI sources, leaving
the caller to destroy the `Config` when done. The operation reports its outcome
through the result's terminal status; byte counts and outputs are delivered via
caller out-parameters, never as the result type.

#### Scenario: Initialize a caller-owned Config

- **WHEN** `fun_config_init` is called with a caller `Config`, a valid app name
  and the process `argc`/`argv`
- **THEN** the result completes with success
- **AND** the `Config` reads the cascaded sources: CLI, then environment, then INI

#### Scenario: Reject an empty app name

- **WHEN** `fun_config_init` is called with an empty app name
- **THEN** the result completes with `ERROR_CODE_CONFIG_INVALID_APP_NAME`

#### Scenario: Reject a NULL Config

- **WHEN** `fun_config_init` is called with a NULL `Config`
- **THEN** the result completes with `ERROR_CODE_NULL_POINTER`

#### Scenario: Environment identity lookup failure fails initialization
- **WHEN** `app_name` is NULL and the environment lookup for `FUNDAMENTAL_APP_NAME` returns a platform error or exhausts its retry bound
- **THEN** initialization completes with `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED`
- **AND** it does not fall back to argv or truncate the identity
- **AND** the Config is zeroed

#### Scenario: Identity lookup allocation failure fails initialization
- **WHEN** `app_name` is NULL and the allocation needed to size `FUNDAMENTAL_APP_NAME` fails
- **THEN** initialization completes with that allocation error
- **AND** it does not fall back to argv or truncate the identity
- **AND** the Config is zeroed

#### Scenario: CLI parser error fails initialization
- **WHEN** CLI parsing reports an error for the supplied arguments
- **THEN** initialization completes with that error
- **AND** any entries the parser already inserted and other partial state are released and the Config is zeroed

### Requirement: Application Identity Resolution

When `fun_config_init` receives a NULL `app_name`, the config module SHALL resolve
the application identity before loading: first from `FUNDAMENTAL_APP_NAME`, then
from `basename(argv[0])` (directory and trailing `.exe` stripped), then no
identity. The basename step SHALL be skipped, without dereferencing a NULL
`argv`, when `argv` is NULL, `argc` is 0, or `argv[0]` is NULL or empty.

#### Scenario: Identity from the environment

- **WHEN** `app_name` is NULL and `FUNDAMENTAL_APP_NAME` is set to `myapp`
- **AND** `argv[0]` is also present as `other-app`
- **THEN** the `Config` is loaded as if `app_name` were `myapp`
- **AND** the INI file `myapp.ini` and the `MYAPP_` environment prefix are used

#### Scenario: Identity from the program name

- **WHEN** `app_name` is NULL and `FUNDAMENTAL_APP_NAME` is unset
- **AND** `argv[0]` is `/usr/local/bin/fundamental-cli.exe`
- **THEN** the resolved app name is `fundamental-cli`
- **AND** the `FUNDAMENTAL_CLI_` environment prefix is used

#### Scenario: No identity at all

- **WHEN** `app_name` is NULL, `FUNDAMENTAL_APP_NAME` is unset, and `argv` cannot
  supply a resolvable `argv[0]` (NULL `argv`, `argc` is 0, or `argv[0]` is NULL
  or empty)
- **THEN** the basename step is skipped and a NULL `argv` is never dereferenced
- **AND** no INI file is loaded, no environment prefix is used, and only
  `--config:` command-line values are read

### Requirement: Uncapped Lazy INI Loading

The config module SHALL load INI lazily without the former 64 KiB cap
(`CONFIG_INI_MAX_BYTES` remains the parse bound) via the file-handle/stream
APIs, without probing the path with `stat`, without an `lseek` size probe, or
comparing bytes read to a pre-read path size to decide how much to read.
Handle metadata queries are allowed: the guard stamp and
`fun_file_read_at()`'s internal clamp.
`fun_config_init()` SHALL NOT open/read the file; accessors report failures;
absent paths yield zero pairs.

#### Scenario: INI file larger than the previous cap loads fully

- **WHEN** the INI file is larger than 64 KiB but within `CONFIG_INI_MAX_BYTES`
  and an accessor (`fun_config_get_string()` or `fun_config_for_each_ini()`)
  triggers loading
- **THEN** every parseable entry is loaded through the lazy pump
- **AND** no entry is silently dropped for exceeding the former 64 KiB window

#### Scenario: Missing INI file

- **WHEN** the INI file does not exist and a Config is initialized
- **THEN** initialization succeeds
- **AND** an INI lookup reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND` and
  `fun_config_for_each_ini()` succeeds with zero pairs
- **AND** configuration still comes from the CLI and environment sources

#### Scenario: Open or read failure

- **WHEN** the INI file exists but cannot be opened or read, for example because
  of a permission denial or a refused platform I/O ring under seccomp or
  pre-22000 Windows
- **THEN** initialization succeeds without reporting that failure
- **AND** the first accessor that reaches the INI source reports the failure

#### Scenario: Reading uses the handle, not a size probe

- **WHEN** the INI source is lazily loaded through an accessor
- **THEN** the file is read through the file-handle/stream APIs
- **AND** no `stat`/`lseek` size probe or pre-read path size comparison decides
  how much to read
- **AND** the only handle metadata queries are the guard stamp and
  `fun_file_read_at()`'s internal size clamp

### Requirement: INI Entry Bounds

The config module SHALL bound each INI entry by `CONFIG_INI_KEY_MAX` (256) and
`CONFIG_INI_VALUE_MAX` (2048); a key or value longer than its bound SHALL cause
the whole line to be ignored rather than truncated or rejected as a load error.
The parser SHALL bound total parsed bytes by `CONFIG_INI_MAX_BYTES` (2 MiB), and
SHALL size the per-line carry buffer by `CONFIG_INI_LINE_MAX` (key + value + `=`
+ CRLF + 64 bytes slack).

#### Scenario: Overlong key is ignored

- **WHEN** an INI line has a key longer than `CONFIG_INI_KEY_MAX`
- **THEN** the whole line produces no key/value pair
- **AND** other lines still load

#### Scenario: Overlong value is ignored

- **WHEN** an INI line has a value longer than `CONFIG_INI_VALUE_MAX`
- **THEN** the whole line produces no key/value pair
- **AND** other lines still load

#### Scenario: Within-bounds entries load

- **WHEN** an INI line's key and value are at or below their bounds
- **THEN** the pair is parsed and stored with its key and value exactly as read

#### Scenario: Total parsed bytes past the cap

- **WHEN** the INI input totals more than `CONFIG_INI_MAX_BYTES`
- **THEN** bytes past the cap are not parsed
- **AND** a key whose text begins past 2 MiB is unreachable until the cap is raised

#### Scenario: A single line longer than the carry buffer

- **WHEN** an INI line is longer than `CONFIG_INI_LINE_MAX`
- **THEN** that line is ignored rather than carried forever
- **AND** the lexer resynchronises at the next line ending

### Requirement: Incremental INI Lexer Parity

The INI read path SHALL be driven by an incremental lexer with a line-sized carry
buffer whose results SHALL be identical to the former whole-buffer parse when its
input is split at every byte boundary, including a `\r\n` sequence split across
chunk boundaries. Comment, blank and malformed lines SHALL be skipped by the
lexer exactly as before.

#### Scenario: Identical results across arbitrary chunk splits

- **WHEN** the same INI input is fed to the lexer split at every possible byte
  boundary
- **THEN** the set of key/value pairs produced is byte-for-byte identical in
  every case
- **AND** comment, blank and malformed lines are absent from the result

#### Scenario: CRLF split across chunks

- **WHEN** the `\r` and `\n` of a line ending fall into different chunks
- **THEN** the line is still terminated correctly
- **AND** its key/value is parsed as if the `\r\n` were in one chunk

### Requirement: Duplicate INI Keys Keep the First Value

When an INI file contains the same key more than once, cascade reads SHALL silently keep the first value and ignore later occurrences: getters and `fun_config_has()` report no error and `fun_config_for_each_ini()` visits the key once with its first value, with no duplicate diagnostic for later occurrences. `fun_config_set_ini()` SHALL update and `fun_config_remove_ini()` SHALL remove every matching duplicate line. Duplicates are exposed only by the opt-in scanner and validation helper.

#### Scenario: First occurrence wins

- **WHEN** the INI file contains `key = first` followed later by `key = second`
- **THEN** `fun_config_get_string` returns `first`
- **AND** no error is reported

#### Scenario: Write updates every duplicate

- **WHEN** the INI file contains `key = first` followed later by `key = second`
- **AND** `fun_config_set_ini(config, "key", "written")` is called
- **THEN** the call succeeds with result value `true`
- **AND** both lines become `key = written`
- **AND** a fresh load returns `written` for `key`

#### Scenario: Remove deletes every duplicate line

- **WHEN** the INI file contains `key = first` followed later by `key = second`
- **AND** `fun_config_remove_ini(config, "key")` is called
- **THEN** the call succeeds with result value `true`
- **AND** both lines are removed
- **AND** a fresh load reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND` for `key`

#### Scenario: Scanner reports both duplicate lines

- **WHEN** the INI file contains `key = first` followed by `key = second`
- **AND** `fun_config_for_each_ini_line()` is called
- **THEN** both physical lines are ENTRY records with their 1-based line numbers
- **AND** the second occurrence has `duplicate` true and the first false
- **AND** cascade read accessors still return `first`

#### Scenario: Validation reports the later duplicate occurrence

- **WHEN** the INI file contains `key = first` followed by `key = second`
- **AND** `fun_config_validate_ini()` is called
- **THEN** exactly one duplicate-key issue is reported on the second line's 1-based line number with key `key`
- **AND** no issue is reported for the first line
- **AND** cascade read accessors still return `first`

### Requirement: Exact Key Matching for Writes

The config module SHALL match a `fun_config_set_ini` key only when a line's key equals the requested key byte for byte after trimming the line's leading whitespace and the key's trailing whitespace. A key that another key has as a prefix SHALL NOT match it. Every matching line whose raw value token differs from the requested value under trim/unquote comparison SHALL be rewritten, including duplicates; lines whose raw token already equals it remain unchanged (Idempotent Write).

#### Scenario: Prefix key is not matched

- **WHEN** the file contains `fundamental_extra = keep` and no line for `fundamental`
- **AND** `fun_config_set_ini(config, "fundamental", "v2")` is called
- **THEN** the `fundamental_extra` line is unchanged
- **AND** a new `fundamental` line is appended

#### Scenario: Only the last duplicate line is rewritten

- **WHEN** earlier duplicates already read back as requested (`k = 9`) and only the last duplicate differs (`k = 1`)
- **AND** `fun_config_set_ini(config, "k", "9")` is called
- **THEN** only that last duplicate line is modified, becoming `k = 9`
- **AND** each earlier `k = 9` line remains byte-identical because it already reads back as `9`, while every matching line whose value differs is rewritten

#### Scenario: Every duplicate line is rewritten

- **WHEN** the file contains `k = 1` followed later by `k = 2`
- **AND** `fun_config_set_ini(config, "k", "9")` is called
- **THEN** both lines become `k = 9`
- **AND** the reader returns `9`

#### Scenario: Keys are case-sensitive

- **WHEN** the file contains `Host = localhost` and no line for `host`
- **AND** `fun_config_set_ini(config, "host", "remote")` is called
- **THEN** `Host = localhost` is unchanged
- **AND** a new `host` line is appended

### Requirement: Lossless CLI and Environment Storage
The config module SHALL store every CLI and environment value in per-entry dynamically sized storage owned by the Config, without a fixed per-source capacity. Values SHALL be returned intact regardless of how many or how large other values are. Storage errors SHALL propagate, and `fun_config_destroy()` SHALL free every stored copy.

#### Scenario: Environment value survives many large lookups
- **WHEN** 12 other keys each resolve an environment value of about 900 bytes
- **AND** the target environment variable is set to `env_value`
- **AND** the INI file contains `target = ini_value`
- **THEN** `fun_config_get_string()` for the target key returns `env_value` with success

#### Scenario: CLI value survives many large arguments
- **WHEN** 12 `--config:fillN=<about 900 bytes>` arguments precede `--config:target=cli_value`
- **AND** the INI file contains `target = ini_value`
- **THEN** `fun_config_init()` succeeds
- **AND** `fun_config_get_string()` for the target key returns `cli_value` with success

#### Scenario: Values longer than the old pools
- **WHEN** a CLI value or an environment value is 2000 bytes or longer
- **THEN** `fun_config_get_string()` returns the complete value with the exact length
- **AND** no prefix truncation occurs

#### Scenario: Later CLI argument replaces earlier value
- **WHEN** `--config:key=first` is followed by `--config:key=second`
- **THEN** initialization succeeds and `fun_config_get_string()` returns `second`
- **AND** the replaced value is released on substitution without leak or double free, and destroy releases remaining copies

#### Scenario: CLI parser error releases argument copies
- **WHEN** `fun_cli_parse_args()` receives a `--config:` argument and the output map reports an error
- **THEN** it returns that error
- **AND** the key and value copies created for that argument are freed
- **AND** no partial entry is left in the map

#### Scenario: Destroy releases CLI and environment storage
- **WHEN** a Config holding CLI values and cached environment values is destroyed
- **THEN** `fun_config_destroy()` succeeds and releases every owned key and value copy

### Requirement: Environment Value Sizing and Retry
Environment lookup SHALL support values up to platform environment limits by querying or measuring the required buffer size including the terminating NUL and retrying with a buffer of that size. Values SHALL never be returned truncated. Retries SHALL be bounded; exhausting the bound or receiving an invalid required size SHALL report `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED`.

#### Scenario: Value longer than the initial lookup buffer
- **WHEN** an environment variable holds a 2000-byte value
- **AND** `fun_config_get_string()` is called for its key
- **THEN** the complete 2000-byte value is returned with success
- **AND** this holds for both the environment-vector path and the platform lookup path

#### Scenario: Too-small buffer reports exact required size
- **WHEN** the platform environment lookup is called with a buffer smaller than the value
- **THEN** it reports buffer-too-small
- **AND** the reported required size including the terminating NUL equals the value length plus one
- **AND** no byte outside the provided buffer is written

#### Scenario: Invalid lookup arguments report platform error
- **WHEN** the platform environment lookup is called with a NULL or empty name, a NULL output buffer, a zero buffer size, or a NULL out-length pointer
- **THEN** it returns the platform-error status
- **AND** when the out-length pointer is non-NULL it is set to zero

#### Scenario: Environment change during lookup is retried
- **WHEN** the lookup callback reports too-small with a required size and the next call returns the value
- **THEN** the sizing helper retries with the required size
- **AND** returns the complete value copy

#### Scenario: Retry bound exhaustion is an error
- **WHEN** the lookup callback keeps reporting too-small on every attempt up to the retry bound
- **THEN** the sizing helper reports `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED`
- **AND** no truncated value is returned

#### Scenario: Invalid required size is rejected
- **WHEN** the lookup callback reports too-small with a required size of zero, no larger than the offered capacity, or `SIZE_MAX`
- **THEN** the sizing helper reports `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED`
- **AND** no truncated value is returned

### Requirement: Environment Lookup Failure Propagation
If no CLI value exists for a key and the environment lookup or its cache insertion fails, `get_string`, `get_int`, `get_bool` and `fun_config_has` SHALL report that error with no value and SHALL NOT fall through to the INI source. Platform lookup failures SHALL be reported as `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED`; allocation errors SHALL propagate unchanged.

#### Scenario: Lookup failure does not fall back to INI
- **WHEN** the environment lookup for a key fails
- **AND** the INI file contains `key = ini_value`
- **THEN** `fun_config_get_string()` returns that failure error and not `ini_value`
- **AND** platform root-cause failures map to `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED`
- **AND** `fun_config_get_int()` and `fun_config_get_bool()` return the same error
- **AND** `fun_config_has()` returns false with the same error

#### Scenario: Default wrappers do not hide lookup failures
- **WHEN** the environment lookup fails for a key
- **AND** `fun_config_get_string_or_default()`, `fun_config_get_int_or_default()` or `fun_config_get_bool_or_default()` is called
- **THEN** the lookup error is returned
- **AND** the default value is not returned

#### Scenario: Default wrappers do not hide parse errors
- **WHEN** a key resolves to a value that is not a valid integer or boolean
- **AND** the matching `*_or_default()` function is called
- **THEN** `ERROR_CODE_CONFIG_PARSE_ERROR` is returned
- **AND** the default value is not returned

#### Scenario: CLI value short-circuits environment failure
- **WHEN** the key is supplied on the command line
- **AND** the environment lookup for that key would fail
- **THEN** the getter returns the CLI value with success
- **AND** the environment lookup is not performed

#### Scenario: Allocation failure during lookup sizing propagates
- **WHEN** the lookup callback reports a required size whose allocation fails
- **THEN** the sizing helper returns that allocation error, not `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED`
- **AND** no value or truncated prefix is returned

### Requirement: Linux Environment Fallback Completeness
With `fun_arch_set_envp(NULL)`, the Linux fallback SHALL find variables whose name begins beyond 64 KiB and return values that cross the 64 KiB boundary in full. Chunk boundaries SHALL NOT change whether a name matches or the bytes of its value.

#### Scenario: Name beyond 64 KiB is found
- **WHEN** the environment block is larger than 64 KiB
- **AND** the requested variable name and its `=` occur entirely after the first 64 KiB
- **AND** `fun_arch_set_envp(NULL)` is in effect
- **THEN** the lookup succeeds and returns the complete value

#### Scenario: Name straddling 64 KiB is found
- **WHEN** the requested variable name starts before the first 64 KiB of a larger block and its `=` separator lies beyond the first 64 KiB
- **THEN** the lookup succeeds and returns the complete value

#### Scenario: Value straddling 64 KiB is returned whole
- **WHEN** a variable's name and `=` lie before the first 64 KiB of a larger block and its value continues past the first 64 KiB
- **THEN** the lookup returns the complete value with its full length and content
- **AND** not a prefix limited to the first 64 KiB

#### Scenario: Chunk boundaries preserve matches
- **WHEN** a variable's name, `=` separator, value or terminating NUL is split across a 4096-byte chunk boundary
- **THEN** the lookup result and returned value bytes are identical to a block containing that entry in one read

### Requirement: Application Name Bounds
An effective application name (explicit, `FUNDAMENTAL_APP_NAME`, or argv basename) whose length is at least `CONFIG_APP_NAME_MAX` bytes SHALL be rejected with `ERROR_CODE_CONFIG_INVALID_APP_NAME` instead of truncated. `FUNDAMENTAL_APP_NAME` SHALL be read in full before validation; an empty `FUNDAMENTAL_APP_NAME` falls through to argv as before.

#### Scenario: Overlong explicit app name rejected
- **WHEN** `fun_config_init()` is called with an explicit app name of `CONFIG_APP_NAME_MAX` bytes
- **THEN** initialization completes with `ERROR_CODE_CONFIG_INVALID_APP_NAME`

#### Scenario: Longest valid app name accepted
- **WHEN** `fun_config_init()` is called with an app name of `CONFIG_APP_NAME_MAX - 1` bytes
- **THEN** initialization succeeds
- **AND** that full name is used for environment-prefix lookups
- **AND** INI loading and path capture are skipped because `{app_name}.ini` is a 259-byte component
- **AND** `ini_path_valid` is false and `fun_config_set_ini()` returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`

#### Scenario: Overlong FUNDAMENTAL_APP_NAME rejected
- **WHEN** `app_name` is NULL
- **AND** `FUNDAMENTAL_APP_NAME` holds a value of at least `CONFIG_APP_NAME_MAX` bytes
- **AND** `argv` supplies a valid program name
- **THEN** initialization completes with `ERROR_CODE_CONFIG_INVALID_APP_NAME`
- **AND** the environment value is neither truncated nor replaced by the argv fallback

#### Scenario: Overlong FUNDAMENTAL_APP_NAME longer than lookup buffer rejected
- **WHEN** `app_name` is NULL
- **AND** `FUNDAMENTAL_APP_NAME` holds a 2000-byte value
- **AND** `argv` supplies a valid program name
- **THEN** initialization completes with `ERROR_CODE_CONFIG_INVALID_APP_NAME`
- **AND** not a lookup failure or truncated identity

#### Scenario: Empty FUNDAMENTAL_APP_NAME falls through
- **WHEN** `app_name` is NULL
- **AND** `FUNDAMENTAL_APP_NAME` exists with an empty value
- **AND** `argv[0]` is a valid program path
- **THEN** the app name is resolved from the `argv[0]` basename as before

#### Scenario: Overlong argv basename rejected
- **WHEN** `app_name` is NULL and `FUNDAMENTAL_APP_NAME` is not set
- **AND** the `argv[0]` basename after `.exe` stripping is at least `CONFIG_APP_NAME_MAX` bytes
- **THEN** initialization completes with `ERROR_CODE_CONFIG_INVALID_APP_NAME`

#### Scenario: 255-byte argv basename with .exe suffix accepted
- **WHEN** `app_name` is NULL and `FUNDAMENTAL_APP_NAME` is not set
- **AND** `argv[0]` is a path whose basename is 255 bytes followed by `.exe` (259 raw bytes)
- **THEN** the stripped basename is 255 bytes and initialization succeeds
- **AND** the full stripped name is used for environment-prefix lookups

### Requirement: Portable INI Path Limits
The config module SHALL apply one portable rule on all platforms: treat the INI source as absent (skip INI loading/path capture) when `{app_name}.ini` exceeds 255 bytes or the raw full path length reaches 260 bytes. Raw length is `strlen(exe_dir)` + one separator unless `exe_dir` ends in `/` or `\` + `strlen(app_name)` + 4, computed before `Path` rendering/normalization. Initialization succeeds with full env prefix, `ini_path_valid` false, and `set_ini` returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`.

#### Scenario: Normal short app name loads its INI file
- **WHEN** `fun_config_init()` is called with a short app name whose filename component is at most 255 bytes and whose raw full path length is shorter than 260 bytes
- **AND** the matching `{app_name}.ini` file exists with a key/value pair
- **THEN** initialization succeeds and the INI pair is available through the cascade

#### Scenario: Filename component over 255 bytes skips INI loading
- **WHEN** `fun_config_init()` is called with an app name of 252 or 255 bytes, producing a `{app_name}.ini` component longer than 255 bytes
- **THEN** initialization succeeds and environment-prefix lookups use the full app name
- **AND** INI loading and path capture are skipped: `ini_path_valid` is false and the captured path buffer is empty
- **AND** `fun_config_set_ini()` returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** initialization does not return `ERROR_CODE_PATH_TOO_LONG` or `ERROR_CODE_FILE_IO_FAILED`

#### Scenario: Raw full INI path of 260 bytes or more skips INI loading
- **WHEN** `strlen(exe_dir)` plus a separator (unless `exe_dir` ends in `/` or `\`) plus `strlen(app_name) + 4` is at least 260 bytes, even though the `{app_name}.ini` component is at most 255 bytes
- **AND** this raw length is computed before `Path` parsing, rendering or normalization
- **THEN** initialization succeeds and environment-prefix lookups use the full app name
- **AND** INI loading and path capture are skipped: `ini_path_valid` is false and the captured path buffer is empty
- **AND** `fun_config_set_ini()` returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** initialization does not return `ERROR_CODE_PATH_TOO_LONG` or `ERROR_CODE_FILE_IO_FAILED`

### Requirement: Transformed Environment Name Is Not Truncated
The environment variable name built from the sanitised app-name prefix and transformed key SHALL be constructed at full length without a 512-byte truncation. Allocation failure SHALL propagate as an allocation error without producing or looking up a partial name.

#### Scenario: Long transformed name is matched in full
- **WHEN** the app name and key produce an environment variable name longer than 512 bytes
- **AND** an environment variable with that exact full name is set
- **THEN** `fun_config_get_string()` returns its value with success

#### Scenario: Truncated prefix is not used
- **WHEN** the transformed name exceeds 512 bytes
- **AND** the environment contains only a variable named with the 511-byte truncated prefix
- **THEN** the lookup does not match that variable
- **AND** the cascade continues to the INI source or reports the key as not found

#### Scenario: Name builder allocation failure is reported
- **WHEN** the full-length environment name builder is given an allocator that returns an allocation error
- **THEN** it returns that allocation error
- **AND** it produces no name pointer

### Requirement: Streaming INI Rewrite Without a Size Cap

`fun_config_set_ini` SHALL process the source incrementally through a streaming line transform and SHALL NOT load the whole INI file into a single memory buffer or impose a whole-file write cap. Files and rewritten results larger than the former 64 KiB cap SHALL be written, and the write path SHALL NOT be bounded by the read/parse `CONFIG_INI_MAX_BYTES` cap. The >64 KiB rewrite and append cases are recorded under Distinguishable Write Failures as size-removal checks.

#### Scenario: Write past the read/parse cap

- **WHEN** the INI file is larger than `CONFIG_INI_MAX_BYTES`
- **AND** `fun_config_set_ini()` updates a key near the start of the file, leaving the rewritten result larger than `CONFIG_INI_MAX_BYTES`
- **THEN** the call succeeds
- **AND** the entire file, including bytes past `CONFIG_INI_MAX_BYTES`, is preserved outside the changed value token

### Requirement: Write Matching Uses Raw Line Rules

The write path SHALL match with raw INI line rules rather than reader entry bounds: lines whose key exceeds `CONFIG_INI_KEY_MAX`, value exceeds `CONFIG_INI_VALUE_MAX`, or length exceeds `CONFIG_INI_LINE_MAX` SHALL still match and rewrite on a key match. An overlong-key line stays reader-invisible; a shortened line within bounds may become readable. Value equality uses raw trim/unquote comparison, so an identical token is a no-op. Matching/rewriting SHALL stream without whole-line buffering.

#### Scenario: Overlong key line is matched and rewritten

- **WHEN** the file contains a line with a key longer than `CONFIG_INI_KEY_MAX` and the same key is set to a new value
- **THEN** that line's value token is replaced
- **AND** the rest of the line is byte-identical
- **AND** a fresh load still ignores the overlong key

#### Scenario: Identical overlong line value is a no-op

- **WHEN** the file contains a line with a key longer than `CONFIG_INI_KEY_MAX` whose value token is `"fast"` and the same key is set to `fast`
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical
- **AND** no temporary file is created

#### Scenario: Overlong value line is rewritten

- **WHEN** a matching line has a value longer than `CONFIG_INI_VALUE_MAX` and a short value is set
- **THEN** the value token is replaced with the encoded value
- **AND** formatting outside the value token is preserved
- **AND** a fresh load reads back the short value because the rewritten line now fits the reader bounds

#### Scenario: Line longer than the carry buffer is rewritten

- **WHEN** the file contains a matching line longer than `CONFIG_INI_LINE_MAX` and the key is set to a short new value
- **THEN** the line is matched and its value token is replaced
- **AND** a fresh load reads back the new value when the rewritten line fits the carry buffer
- **AND** every unrelated line, including other lines longer than `CONFIG_INI_LINE_MAX`, is preserved byte-for-byte

### Requirement: Atomic INI Replacement

A changed write SHALL be written to an exclusively created temporary file in the target's directory, flushed, and atomically substituted for the target. The target SHALL hold either its original bytes or the complete rewritten file, never a partial write. Every failure before substitution SHALL leave the target byte-identical and remove the temporary file, including on Windows when the copied target DACL lacks `DELETE` and the directory lacks delete-child rights.

#### Scenario: Successful replacement leaves no temporary file

- **WHEN** a key is successfully written
- **THEN** the target contains the complete rewritten file
- **AND** no temporary file created by the write remains in the target's directory
- **AND** other directory entries are unchanged

#### Scenario: Readers never observe partial content

- **WHEN** another reader opens the target while a changed write is between its flushed temporary file and the atomic replacement
- **THEN** the reader observes the complete old file
- **AND** after the replacement the reader observes the complete new file
- **AND** never a partially written file

#### Scenario: Directory write access is required

- **WHEN** the target file itself is readable and writable but its directory denies creating files
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical
- **AND** no temporary file remains

#### Scenario: Windows cleanup with a non-deletable target DACL

- **WHEN** on Windows the target DACL allows read/write but not `DELETE`, the target directory allows creating files but not deleting children, and replacement fails
- **THEN** the write returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical
- **AND** no `.funi-<pid>-<attempt>.tmp` remains in the target directory

#### Scenario: Stream or flush failure cleans up

- **WHEN** reading the source, writing the temporary file or flushing the temporary file fails
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical
- **AND** the temporary file is removed

### Requirement: Temporary File Naming and Limits

The temporary file SHALL be created in the target's directory as `.funi-<pid>-<attempt>.tmp`, with decimal `<pid>` and `<attempt>` `0`..`63`; the basename is at most 23 bytes. An attempt is rejected with `ERROR_CODE_CONFIG_INI_WRITE_FAILED` before creation when the directory prefix plus that attempt's actual basename is `>= CONFIG_INI_PATH_MAX` (260) excluding NUL, on every platform including Linux. Only an exclusive-create collision advances the attempt; 64 collisions fail.

#### Scenario: Temporary filename format and component length

- **WHEN** a changed write creates its temporary file
- **THEN** the basename matches `.funi-<pid>-<attempt>.tmp` with the current process id and an attempt from `0` to `63`
- **AND** the basename length is at most 23 bytes
- **AND** the file is in the target's directory

#### Scenario: Existing candidate collision retries the next attempt

- **WHEN** a sentinel file already exists at `.funi-<pid>-0.tmp` in the target's directory
- **AND** a changed write runs in that process
- **THEN** the write uses `.funi-<pid>-1.tmp` and succeeds
- **AND** the sentinel file is byte-identical and is not followed or overwritten
- **AND** no temporary file created by the write remains

#### Scenario: Collision exhaustion fails cleanly

- **WHEN** files already exist at every candidate `.funi-<pid>-0.tmp` through `.funi-<pid>-63.tmp`
- **THEN** the write returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target and all 64 pre-existing files are byte-identical

#### Scenario: Temporary path reaches the portable limit

- **WHEN** for the attempted candidate the target's directory prefix plus that attempt's actual basename length excluding NUL is greater than or equal to `CONFIG_INI_PATH_MAX` (260)
- **THEN** the write returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED` before creating that temporary file
- **AND** the target is byte-identical
- **AND** no temporary file remains
- **AND** this 260-byte check applies on Linux as well as Windows, independent of Linux `PATH_MAX`

#### Scenario: Existing candidate symbolic link is never followed

- **WHEN** a symbolic link already exists at `.funi-<pid>-0.tmp` and points to a victim file
- **AND** a changed write runs in that process
- **THEN** the write does not open through or modify the link or the victim
- **AND** the write uses `.funi-<pid>-1.tmp` and succeeds
- **AND** the target holds the complete rewritten file and no temporary file created by the write remains

#### Scenario: Existing candidate directory is a collision

- **WHEN** a directory already exists at `.funi-<pid>-0.tmp` in the target's directory
- **AND** a changed write runs in that process
- **THEN** the write treats that candidate as a collision without modifying the directory
- **AND** the write uses `.funi-<pid>-1.tmp` and succeeds

#### Scenario: Stale temporary file after a crash

- **WHEN** a previous crashed process with a different pid left `.funi-<other-pid>-0.tmp` with sentinel bytes in the target's directory
- **THEN** config loading ignores that temporary file
- **AND** a changed write uses its own pid-based candidate, succeeds, and replaces the target
- **AND** the stale file is byte-identical and does not block the write

### Requirement: Post-Replacement Directory Sync Failure

On Linux, after the atomic rename the target's directory SHALL be synced so the replacement is durable. Directory-sync errors `EINVAL`, `ENOTSUP`/`EOPNOTSUPP` and `ENOSYS` SHALL be tolerated as unsupported and report success. Other directory-sync errors, such as `EIO` or `ENOSPC`, SHALL return `ERROR_CODE_CONFIG_INI_WRITE_FAILED` even though the target already holds the complete rewritten file; no temporary file remains.

#### Scenario: Directory sync failure is reported after replacement

- **WHEN** the atomic rename succeeds and the directory sync fails with a non-unsupported error such as `EIO`
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target contains the complete rewritten file
- **AND** no temporary file remains

#### Scenario: Unsupported directory sync error is tolerated

- **WHEN** the atomic rename succeeds and the directory sync reports `EINVAL`, `ENOTSUP`, `EOPNOTSUPP` or `ENOSYS`
- **THEN** the call succeeds with result value `true`
- **AND** the target contains the complete rewritten file
- **AND** no temporary file remains

#### Scenario: Retry after directory sync failure succeeds as a no-op

- **WHEN** the caller retries the same key/value write after a directory-sync failure was reported
- **THEN** the retry reads the rewritten file, sees every matching line already reads back identically, and succeeds with result value `true`
- **AND** it creates no temporary file, performs no replacement and performs no directory sync
- **AND** the directory entry from the earlier rename remains unsynced until some other operation syncs it

### Requirement: Replacement Preserves Target Metadata

Replacing the INI file SHALL preserve platform target metadata. On Windows, `ReplaceFileW` SHALL preserve the target's attributes and ACLs, including hidden. On Linux, `fchmod` SHALL apply the target's full mode bits (`st_mode & 07777`) to the temporary file, and `fchown` to the target's uid/gid SHALL be attempted first and ignored on failure; an unprivileged caller therefore gets a replacement owned by the caller, while a successful privileged `fchown` preserves the owner.

#### Scenario: Windows attributes and ACLs are preserved

- **WHEN** a hidden regular INI file with access-control entries is replaced on Windows
- **THEN** the replacement remains hidden
- **AND** the access-control entries are preserved
- **AND** the content is updated

#### Scenario: Linux permission mode is preserved

- **WHEN** a regular INI file with mode `0640` is replaced on Linux
- **THEN** the replacement has mode `0640`
- **AND** the content is updated

#### Scenario: Linux special mode bits are preserved

- **WHEN** a regular INI file with a mode including a special bit within `07777` is replaced on Linux
- **THEN** the replacement has the same `st_mode & 07777` bits
- **AND** the content is updated

#### Scenario: Unprivileged Linux replacement changes owner to caller

- **WHEN** an unprivileged caller replaces an INI file owned by another user in a directory writable by the caller
- **THEN** the replacement is owned by the caller
- **AND** the permission mode is preserved

#### Scenario: Privileged Linux replacement preserves owner

- **WHEN** a privileged caller whose `fchown` succeeds replaces an INI file owned by another user
- **THEN** the replacement keeps the original owner uid and gid
- **AND** the permission mode is preserved

#### Scenario: Linux fchown failure still preserves mode

- **WHEN** `fchown` on the temporary file fails
- **THEN** the write still succeeds
- **AND** the replacement is owned by the caller
- **AND** the permission mode is preserved

### Requirement: Windows Temporary File ACL Restriction

On Windows, a changed write's temporary INI file SHALL use the DACL of the already-open source file handle (not re-read from the path) so the temporary file never has a broader ACL than the source while it exists.

#### Scenario: Windows temporary file never has a broader ACL than the target

- **WHEN** a changed write creates a temporary file for a hidden regular INI file with a restricted DACL on Windows
- **THEN** the temporary file's DACL matches the target's DACL while it exists, including after close and before replacement
- **AND** the temporary file's content is not readable with a broader ACL than the target

#### Scenario: Windows target path swap does not broaden the temporary file ACL

- **WHEN** on Windows the target path is swapped to a permissive file after the source is opened and before the temporary file is created, then restored before replacement
- **THEN** the temporary file's DACL matches the opened source file, not the swapped path
- **AND** the temporary file is removed on a subsequent failure without exposing rewritten content

### Requirement: Lazy INI Opening and Incremental Pumping

`fun_config_init()` SHALL capture the INI path and apply portable path limits
without opening or reading the INI file. The first INI-consulting accessor
(lookup or enumeration) that needs the source and misses the cache SHALL lazily
allocate stream state, open the current path and pump the incremental lexer
into the INI map. CLI and environment hits SHALL NOT open or touch the INI
source. Getters SHALL stop pumping as soon as the requested key is stored, at
EOF, at absence or at the byte cap.

#### Scenario: Deferred open after initialization

- **WHEN** the INI file exists at `fun_config_init()` and is deleted before the
  first INI-consulting accessor
- **THEN** initialization succeeds
- **AND** that accessor reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND` without a file
  I/O error

#### Scenario: Atomic replacement before first open reads the replacement

- **WHEN** the INI file exists at `fun_config_init()` and is atomically
  replaced by a file with different content before the first INI-consulting
  accessor
- **THEN** the first lookup returns values from the replacement file

#### Scenario: CLI and environment hits do not touch the INI file

- **WHEN** a command-line or environment value satisfies a lookup
- **AND** the INI file is missing or unreadable after initialization
- **THEN** the lookup returns the CLI or environment value with success
- **AND** no INI open or read failure is reported

#### Scenario: Lazy pumping resumes across 4 KiB chunks

- **WHEN** the INI file has key/value pairs separated by more than 4 KiB of
  comments, including a `\r\n` split at a 4 KiB chunk boundary
- **THEN** lookups for keys in later chunks return the parsed values
- **AND** the results equal a whole-file parse

#### Scenario: Duplicate keys stay first-wins across lazy chunks

- **WHEN** a duplicate key's first occurrence is in an earlier 4 KiB chunk and
  its second occurrence is in a later chunk
- **THEN** lazy pumping stores and returns only the first value

### Requirement: Drain for INI Existence and Enumeration

`fun_config_has()` and `fun_config_for_each_ini()` SHALL drain any INI-consulted
lazy stream to complete (EOF, byte cap or absence) before reporting; a CLI or
environment hit SHALL short-circuit without touching INI. Any `has()` call that
reaches INI, including a cached key, SHALL drain. On drain failure `has()` SHALL
return false with the error; `for_each_ini()` SHALL return the error with value
zero and call no visitor.

#### Scenario: has on a cached key still drains

- **WHEN** `first = one` precedes a gap larger than 4 KiB and `second = two`
  follows it, and a getter for `first` caches `first` without draining
- **AND** `fun_config_has(config, "first")` is called
- **THEN** it returns true and drains the stream to complete
- **AND** `fun_config_set_ini(config, "second", "changed")` followed by
  `fun_config_get_string(config, "second")` still returns `two`

#### Scenario: for_each_ini drains before an early stop

- **WHEN** the INI file contains `first = one`, a gap larger than 4 KiB, then
  `second = two`, and `fun_config_for_each_ini()` walks it with a visitor that
  returns `false` on `first`
- **THEN** the result visits one pair and drained the stream to complete
- **AND** a later write to `second` leaves `fun_config_get_string()`
  returning the old `two` value

#### Scenario: Drain failure visits no pairs

- **WHEN** the lazy INI open or read fails with the unreadable-file fixture
- **AND** `fun_config_for_each_ini()` is called
- **THEN** it returns that error with result value zero
- **AND** the visitor is not invoked

#### Scenario: has drain failure returns false with the error

- **WHEN** the lazy INI open or read fails with the unreadable-file fixture
- **AND** `fun_config_has(config, "first")` is called
- **THEN** it returns value false with that error

### Requirement: Lazy INI Failure Reporting and Stickiness

`fun_config_init()` SHALL NOT report INI open/read failures. Lazy open/read,
stream I/O, stamp, parse, entry-allocation failures stay sticky until re-init,
in-place reset or successful write; getter misses and INI-consulted
`has()`/`for_each_ini()` return them. Getter cache hits return cached values
despite stickiness; guard stamp-query failure with baseline returns first;
mismatch reset is a miss. `ConfigIniStream` and reset-allocation failures retry
(not stored). Absent paths are error-free.

#### Scenario: Unreadable INI fails on the first accessor and stays sticky

- **WHEN** the INI file exists at the captured path but cannot be opened or read,
  for example by permission denial or a refused platform I/O ring
- **THEN** `fun_config_init()` succeeds
- **AND** the first accessor that reaches the INI source returns the file error
- **AND** a later accessor returns the same sticky error

#### Scenario: Missing, symlink and non-regular paths stay absent

- **WHEN** the captured INI path is missing, a symbolic link, a directory or a FIFO
- **THEN** initialization succeeds
- **AND** an INI lookup reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND`
- **AND** `fun_config_has()` returns false with no error
- **AND** `fun_config_for_each_ini()` succeeds with zero pairs

#### Scenario: ConfigIniStream allocation failure is retried

- **WHEN** allocating the lazy `ConfigIniStream` fails on one accessor and
  succeeds on the next
- **THEN** the first accessor returns the allocation error
- **AND** the next accessor succeeds and reads the INI file

#### Scenario: Cached getter hit ignores sticky failure

- **WHEN** `first = one` precedes a gap larger than 4 KiB, `second = two`
  follows it, and a getter for `first` caches `first`
- **AND** a later chunk read fails with a sticky error
- **THEN** `fun_config_get_string(config, "first")` still returns `one`
- **AND** `fun_config_get_string(config, "second")`,
  `fun_config_has(config, "first")` and `fun_config_for_each_ini()` report the
  sticky error until reset, re-init or a successful write

#### Scenario: Open-time stamp acquisition failure is sticky

- **WHEN** the handle's change-stamp query returns a file `ErrorResult` while
  opening the INI source
- **THEN** the encountering accessor returns that exact file error code
  unchanged and stores it sticky with no baseline stamp (`has_stamp` false)
- **AND** no guard stamp query is attempted without a baseline; getter misses
  and INI-consulted `has()`/`for_each_ini()` return the sticky error, while a
  getter INI cache hit follows the sticky cache-hit rule
- **AND** re-initialisation or a successful write clears the sticky error

#### Scenario: Guard stamp-query failure is sticky and suppresses cached hit

- **WHEN** a baseline stamp exists (`has_stamp` true) and the guard check's
  stamp query returns a file `ErrorResult` during a cached getter hit, getter
  miss, `has()` or `for_each_ini()`
- **THEN** that accessor returns the exact file error code unchanged, stores
  it sticky, and does not fall through to the cached hit
- **AND** a later accessor runs the guard check again; with a one-shot query
  failure cleared and the stamp equal to baseline, a cached getter hit returns
  the cached value while misses and `has()`/`for_each_ini()` return the sticky
  error
- **AND** a later stamp query that succeeds with a different stamp triggers an
  in-place reset that clears sticky; re-initialisation or a successful write
  also clears it

#### Scenario: Entry allocation failure is sticky including cached keys

- **WHEN** a getter for `first` has cached `first`, and a later getter miss
  for `second` pumps a pair whose entry allocation fails
- **THEN** that accessor returns the allocation error
- **AND** later getter misses and INI-consulted `has()`/`for_each_ini()` return
  the same sticky error
- **AND** `fun_config_get_string(config, "first")` still returns its cached
  value
- **AND** re-initialisation or a successful write clears the sticky error

#### Scenario: Re-initialisation clears a sticky lazy error

- **WHEN** a lookup has stored a sticky lazy error
- **AND** the Config is destroyed and re-initialised on the same Config (or a
  fresh Config is initialised) after the file becomes readable
- **THEN** the next accessor retries the INI source and succeeds with no old
  sticky error

### Requirement: INI Stream Invalidation After set_ini

On success `fun_config_set_ini()` SHALL close an open lazy handle and clear a
sticky error; complete/absent caches stay complete and return old cached
values; incomplete streams keep cached pairs first-wins and reopen post-write
path next miss. Failed writes leave stream, handle, cache and position
untouched. A close error returns value false: invalidation completes if close
reset the handle, else aborts sticky with state intact for retry. Reported
values: `Stale In-Memory Snapshot After Write`.

#### Scenario: Failed write leaves stream and cache untouched

- **WHEN** a lazy lookup stopped mid-file and `fun_config_set_ini()` fails
  validation or replacement
- **THEN** the stream stays at its previous position and the cache is unchanged
- **AND** a later lookup resumes from that position

#### Scenario: Successful write clears a sticky lazy error

- **WHEN** an incomplete cache (for example a getter stopped mid-file) has a
  stored sticky error and a later `fun_config_set_ini()` succeeds
- **THEN** the write succeeds with the writer's result value preserved
- **AND** an accessor needing an uncached INI key reopens the post-write file
  instead of returning the old sticky error
- **AND** a getter for an already cached key still returns its cached value

#### Scenario: Complete cache clears sticky but keeps old cached values

- **WHEN** a complete cache has a stored sticky error and a later
  `fun_config_set_ini()` succeeds
- **THEN** the write succeeds and clears the sticky error
- **AND** getters return the old complete cached values without re-reading the
  post-write file

#### Scenario: Close failure with handle still open aborts invalidation

- **WHEN** the lazy INI handle is open, the write succeeds, and closing the
  handle fails leaving `FileHandle.is_open` true
- **THEN** the write result carries the close error with value false
- **AND** the stream, handle, cache and position remain intact with the close
  error sticky
- **AND** a later `fun_config_set_ini()` whose close succeeds completes
  invalidation and returns success

#### Scenario: Close failure after handle reset still completes invalidation

- **WHEN** the lazy INI handle is open, the write succeeds, and closing the
  handle fails after resetting the handle (`FileHandle.is_open` false)
- **THEN** the write result carries the close error with value false
- **AND** normal invalidation completes (complete cache stays complete;
  incomplete cache resets to reopen post-write on the next miss) and sticky is
  cleared as on a normal success
- **AND** a later write does not retry close on the already-closed handle

### Requirement: In-Place INI Modification Detection

The lazy INI stream SHALL capture an internal change stamp (open file object's
size, modification time and change time) at open and after each chunk read.
While the handle is open it SHALL compare the stamp before each INI-consulted
lookup and around chunk reads, recording it anew after a clean read or reset.
A mismatch triggers a cache rebuild from byte 0. Atomic replacement, rename or
delete leaves the open snapshot unchanged. Same-size rewrites within timestamp
granularity may go undetected.

#### Scenario: In-place rewrite refreshes cached keys and drops vanished keys

- **WHEN** the INI file has `keep = old` and `gone = present`, a lookup caches
  `keep`, and the file is then rewritten in place with a size change to
  `keep = new` only
- **THEN** `fun_config_get_string(config, "keep")` returns `new`
- **AND** `fun_config_get_string(config, "gone")` reports
  `ERROR_CODE_CONFIG_KEY_NOT_FOUND`

#### Scenario: Large file shifted in place reparses cleanly from zero

- **WHEN** a file larger than 4 KiB has its first chunk cached, and it is then
  rewritten in place with a size change that shifts a later key
- **THEN** the next lookup replays from byte 0 without a mid-line splice
- **AND** returns the shifted key's current value

#### Scenario: Atomic replacement keeps the old snapshot

- **WHEN** the INI path is atomically replaced by a new same-size file object
  while the lazy handle is open
- **THEN** lookups keep reading the old object's snapshot
- **AND** destroy-and-re-init reads the replacement's content

#### Scenario: External in-place change clears a sticky error

- **WHEN** a sticky lazy error is stored while the handle is open and the file
  is then changed in place
- **THEN** the next lookup detects the stamp change, clears the sticky error and
  replays the current content

### Requirement: Bounded In-Place INI Reload

On an in-place change the lazy stream SHALL retire old cache entries, rebuild
the INI map empty, reset lexer/chunk/carry/parsed bytes/file offset/
completion/sticky state, record the new stamp and pump from byte 0.
`CONFIG_INI_GUARD_MAX_RESTARTS` is 3 (initial pass plus up to 3 resets). A 4th
required reset SHALL record the observed stamp before setting sticky
`ERROR_CODE_FILE_IO_FAILED` with last-pass cache/stream state; cached getter
hits keep the sticky rule, misses/has/for_each return it.

#### Scenario: Restart replays from byte 0 without duplicate corruption

- **WHEN** the first key was cached from chunk one, the file is rewritten in
  place so the first key changes and another key moves within the first chunk
- **THEN** the next lookup restarts at offset 0 and returns the updated values
- **AND** no duplicate of the first key prevents the new value from being stored

#### Scenario: Fourth required reset exceeds the restart bound

- **WHEN** stamps change so that one accessor call detects a 4th required
  reload reset after the initial pass and 3 allowed resets
- **THEN** before returning the stream records the newly observed stamp in its
  stamp state and sets sticky `ERROR_CODE_FILE_IO_FAILED`
- **AND** cache/stream state stays as of the last completed pass and the next
  accessor with unchanged stamp sees no mismatch: cached getter hits return
  cached values while misses and INI-consulted `has`/`for_each` return the
  sticky error
- **AND** a later genuinely new stamp change, re-initialisation or successful
  write clears the sticky error and may reset/reload
- **AND** no unbounded retry loop occurs

### Requirement: INI Pointer Lifetime Across Cache Resets

When an in-place modification reset replaces the INI cache, previously stored
key and value buffers SHALL NOT be freed. They SHALL be detached from the map
and retained in a retired-allocation list until `fun_config_destroy()`. The
replacement map and retirement record SHALL be allocated before detaching
anything; on allocation failure the old cache SHALL stay intact and the
accessor SHALL return the allocation error. Each reload retains the previous
snapshot's buffers until destroy.

#### Scenario: Previously returned key and value pointers stay valid after a reset

- **WHEN** an accessor returned a pointer to a cached INI value and
  `fun_config_for_each_ini()` yielded the cached key and value pointers
- **AND** a later in-place change resets the cache
- **THEN** both previously returned key and value pointers still yield the old
  key/value strings until `fun_config_destroy()`
- **AND** the new lookup returns the updated value from the rebuilt cache

#### Scenario: Allocation failure during reset preserves the old cache

- **WHEN** allocating the retirement record or replacement map fails while
  handling an in-place change during a getter cache hit or when a sticky
  failure exists
- **THEN** that accessor returns the allocation error and it is not stored
  sticky
- **AND** the old cache, its pointer, handle and stream stamp/state remain
  intact and usable
- **AND** a later accessor with allocation available retries the guard reset
  before cache-hit/sticky return (the existing sticky failure still applies if
  it remains)

### Requirement: Remove INI Key Lines

`fun_config_remove_ini(Config *config, String key)` SHALL remove every line matching `key` under the raw-line matching rules of `fun_config_set_ini`, and succeed. A success result SHALL have `value` `true` when at least one line was removed and `false` when no line matched. Each removed line SHALL be deleted together with its line ending; an unterminated final matching line SHALL lose only its own bytes.

#### Scenario: Remove an existing key line

- **WHEN** the INI file contains `name = demo\nmode = fast\n`
- **AND** `fun_config_remove_ini(config, "mode")` is called
- **THEN** the call succeeds with result value `true`
- **AND** the file contains exactly `name = demo\n`

#### Scenario: Remove every duplicate line

- **WHEN** the INI file contains `dup = one\nkeep = x\n  dup\t=\t2 \n`
- **AND** `fun_config_remove_ini(config, "dup")` is called
- **THEN** the call succeeds with result value `true`
- **AND** both matching lines are removed with their line endings
- **AND** the file contains exactly `keep = x\n`

#### Scenario: Remove an unterminated final line

- **WHEN** the INI file contains `keep = yes\nfinal = x` with no trailing newline
- **AND** `fun_config_remove_ini(config, "final")` is called
- **THEN** the call succeeds with result value `true`
- **AND** the file contains exactly `keep = yes\n`
- **AND** the preceding line keeps its line ending

#### Scenario: Only matching key lines are removed

- **WHEN** the file contains `fundamental_extra = keep`, `  ; fundamental = old`, `fundamental` without `=`, and `fundamental = v1`
- **AND** `fun_config_remove_ini(config, "fundamental")` is called
- **THEN** only `fundamental = v1` is removed
- **AND** the prefix key, indented comment and malformed lines are byte-identical
- **AND** the call succeeds with result value `true`

#### Scenario: Raw-line matching removes an overlong-key line

- **WHEN** the file contains a line whose key exceeds `CONFIG_INI_KEY_MAX` and that exact key is removed
- **AND** no other line matches the key
- **THEN** the overlong-key line is removed with its line ending
- **AND** the call succeeds with result value `true`

#### Scenario: Removing the only line leaves an empty file

- **WHEN** the INI file contains only `only = value\n`
- **AND** `fun_config_remove_ini(config, "only")` is called
- **THEN** the call succeeds with result value `true`
- **AND** the file exists and is empty

#### Scenario: Remove lines with an empty value

- **WHEN** the INI file contains `k =\nkeep = 1\nk=` (the final `k=` is unterminated)
- **AND** `fun_config_remove_ini(config, "k")` is called
- **THEN** the call succeeds with result value `true`
- **AND** the first `k =` line is removed together with its line ending
- **AND** the unterminated final `k=` removes only its own bytes
- **AND** the file contains exactly `keep = 1\n`

### Requirement: Remove INI Request Validation and No-Match No-op

`fun_config_remove_ini()` SHALL reject a NULL `Config` or NULL `key` with `ERROR_CODE_NULL_POINTER` and reject keys that fail the `fun_config_set_ini` key dialect rules with `ERROR_CODE_CONFIG_PARSE_ERROR`, leaving the file byte-identical. When no line matches, it SHALL succeed with `value` `false`, leave the file byte-identical, create no temporary file and not require directory write permission.

#### Scenario: Reject NULL arguments

- **WHEN** `fun_config_remove_ini()` is called with a NULL `Config`
- **THEN** it returns `ERROR_CODE_NULL_POINTER`
- **WHEN** it is called with a valid `Config` and a NULL `key`
- **THEN** it returns `ERROR_CODE_NULL_POINTER`
- **AND** the INI file is byte-identical

#### Scenario: Reject keys the dialect cannot represent

- **WHEN** the key is empty, all whitespace, padded with a space or tab, contains `=`, contains CR or LF, or begins with `;` or `#`
- **THEN** `fun_config_remove_ini()` returns `ERROR_CODE_CONFIG_PARSE_ERROR`
- **AND** the INI file is byte-identical
- **AND** no temporary file is created

#### Scenario: No matching line is a no-op

- **WHEN** the file contains only `other = value`
- **AND** `fun_config_remove_ini(config, "missing")` is called
- **THEN** the call succeeds with result value `false`
- **AND** the file is byte-identical and no temporary file is created

#### Scenario: No-match removal does not require directory write access

- **WHEN** the key is absent from the INI file and the target's directory does not allow creating files
- **THEN** `fun_config_remove_ini()` succeeds with result value `false`
- **AND** the file is byte-identical

### Requirement: Remove Preserves Unmatched Bytes and Line Endings

A removal SHALL remove exactly the byte range of each matched line and leave every other byte unchanged in order, including comments, blank lines, unrelated keys, leading indentation, spacing around `=`, trailing whitespace, mixed CRLF/LF line endings and bytes after a NUL byte. A removed CRLF line SHALL remove its `\r\n` ending so no stray `\r` or joined line remains.

#### Scenario: Mixed file keeps every unmatched byte

- **WHEN** the file contains mixed CRLF and LF endings, a comment, a blank line, an unrelated key with formatting, `drop = 1\r\n`, and `after = 2\n`
- **AND** `fun_config_remove_ini(config, "drop")` is called
- **THEN** the result equals the original file with exactly the `drop = 1\r\n` range spliced out
- **AND** the remaining bytes are byte-identical in order with all other lines and line endings unchanged

#### Scenario: CRLF line removal does not leave a stray carriage return

- **WHEN** the file contains `keep = a\r\ndrop = b\r\nafter = c\r\n`
- **AND** `fun_config_remove_ini(config, "drop")` is called
- **THEN** the file contains exactly `keep = a\r\nafter = c\r\n`

#### Scenario: Bytes after a NUL are preserved

- **WHEN** the file text contains a removed matching line before a NUL byte followed by further bytes
- **AND** that key is removed
- **THEN** the matching line is removed from the visible portion
- **AND** the bytes after the NUL are unchanged

### Requirement: Remove INI Error Contract

A removal SHALL follow the `fun_config_set_ini` error contract: `ERROR_CODE_CONFIG_INI_NOT_FOUND` for missing, linked or uncaptured paths (at open or discovered by validation or replacement); `ERROR_CODE_CONFIG_INI_WRITE_FAILED` for non-regular targets and all other read, stream, temp, validation, replacement and post-replacement failures. Failures before replacement leave the target byte-identical and no temporary file.

#### Scenario: Missing, linked or uncaptured INI path

- **WHEN** no INI path was captured, the file is missing, or the target is a symbolic link
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file or link destination is created or modified

#### Scenario: Non-regular target

- **WHEN** the INI path is a directory or a FIFO with no reader
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED` without blocking
- **AND** that path is not replaced or removed

#### Scenario: Failure before replacement leaves the target untouched

- **WHEN** reading the source, writing or flushing the temporary file, a non-missing/non-link target validation (such as a directory or FIFO swap or injected I/O error) or replacement fails
- **THEN** `fun_config_remove_ini()` returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical and no temporary file remains

#### Scenario: Target removed before replacement reports NOT_FOUND

- **WHEN** the INI file was loaded and scanned and is then deleted before the pre-replacement classification or replacement
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created and no temporary file remains

#### Scenario: Target swapped for a symbolic link before replacement

- **WHEN** a regular INI file is loaded and scanned and the path is then replaced by a symbolic link before the pre-replacement classification
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** the symbolic link and its destination remain unchanged
- **AND** no temporary file remains

#### Scenario: Target swapped for a non-regular path before replacement

- **WHEN** a regular INI file is loaded and scanned and the path is then replaced by a directory or FIFO before the pre-replacement classification
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** that path is not replaced or removed
- **AND** no temporary file remains

### Requirement: Remove INI Post-Replacement Failure Reporting

A removal that has already substituted the target SHALL report post-replacement failures using `fun_config_set_ini` semantics: a non-unsupported directory-sync failure reports `ERROR_CODE_CONFIG_INI_WRITE_FAILED`, and a source-close failure after replacement reports `WRITE_FAILED` with result value `false`, even though the target already holds the complete removal result. No temporary file remains, and an unsupported directory-sync error is tolerated as success.

#### Scenario: Directory sync failure is reported after replacement

- **WHEN** the atomic rename succeeds and the directory sync fails with a non-unsupported error such as `EIO`
- **THEN** `fun_config_remove_ini()` returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target contains the complete removal result and no temporary file remains
- **AND** retrying the same key returns success with result value `false` without creating a temporary file, replacing the target or syncing the directory

#### Scenario: Unsupported directory sync error is tolerated

- **WHEN** the atomic rename succeeds and the directory sync reports `EINVAL`, `ENOTSUP`, `EOPNOTSUPP` or `ENOSYS`
- **THEN** the call succeeds with result value `true`
- **AND** the target contains the complete removal result and no temporary file remains

#### Scenario: Source close failure after replacement returns WRITE_FAILED

- **WHEN** replacement succeeds and closing the source file handle then fails
- **THEN** `fun_config_remove_ini()` returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED` with result value `false`
- **AND** the target holds the complete removal result and no temporary file remains

### Requirement: Remove INI Atomic Replacement

A changed removal SHALL use the same atomic temporary-file replacement, temporary naming, metadata and ACL preservation and directory-sync rules as `fun_config_set_ini`, without loading the whole file into one buffer. It SHALL never create a missing target and SHALL leave no temporary file behind on success or failure.

#### Scenario: Successful removal leaves no temporary file

- **WHEN** a matching line is successfully removed
- **THEN** the target holds the complete result
- **AND** no temporary file remains in the target's directory
- **AND** the target metadata rules of `fun_config_set_ini` are preserved

#### Scenario: Removal uses the set_ini temporary naming rules

- **WHEN** a changed removal creates its temporary file
- **THEN** the basename matches `.funi-<pid>-<attempt>.tmp` with attempt `0`..`63` in the target's directory
- **AND** a pre-existing candidate file or symbolic link is treated as a collision without being modified or followed

### Requirement: Remove INI Stream Invalidation

A successful `fun_config_remove_ini()` SHALL apply the same lazy stream invalidation and stale-snapshot rules as a successful `fun_config_set_ini()`, for both result `true` and `false`: close an open handle, keep complete or absent caches stale, reset an incomplete cache to reopen the post-removal file on the next miss, and clear a sticky error. Failed removals leave stream, cache and position untouched; close failures match `fun_config_set_ini()`.

#### Scenario: Cached removed key stays stale until re-initialisation

- **WHEN** the INI file has `keep = yes` and a getter or drain cached that pair
- **AND** `fun_config_remove_ini(config, "keep")` succeeds with result value `true`
- **THEN** `fun_config_get_string(config, "keep")` still returns `yes`
- **AND** after destroy-and-re-init it reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND`

#### Scenario: Incomplete cache reopens the post-removal file

- **WHEN** a getter cached `first = one` and stopped before `second = two`, and `second` is removed successfully
- **THEN** `fun_config_get_string(config, "first")` still returns `one`
- **AND** `fun_config_get_string(config, "second")` reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND`

#### Scenario: Failed removal leaves the stream untouched

- **WHEN** a lazy lookup stopped mid-file and `fun_config_remove_ini()` fails validation, path or replacement
- **THEN** the stream stays at its previous position and the cache is unchanged
- **AND** the result error is the failure error with value `false`

#### Scenario: Successful no-match removal clears a sticky error like a write

- **WHEN** an incomplete cache has a stored sticky lazy error
- **AND** `fun_config_remove_ini()` succeeds with value `false` because the key is absent
- **THEN** the sticky error is cleared and an uncached key reopens the current file on the next miss

#### Scenario: Close failure with handle still open aborts removal invalidation

- **WHEN** the lazy INI handle is open, a removal succeeds, and closing the handle fails leaving `FileHandle.is_open` true
- **THEN** the removal result carries the close error with value `false`
- **AND** the stream, handle, cache and position remain intact with the close error sticky
- **AND** a later successful `fun_config_set_ini()` or `fun_config_remove_ini()` whose close succeeds completes invalidation and returns success

#### Scenario: Close failure after handle reset still completes removal invalidation

- **WHEN** the lazy INI handle is open, a removal succeeds, and closing the handle fails after resetting the handle (`FileHandle.is_open` false)
- **THEN** the removal result carries the close error with value `false`
- **AND** normal invalidation completes (complete cache stays complete; incomplete cache resets to reopen the post-removal file on the next miss) and sticky is cleared
- **AND** a later write or remove does not retry close on the already-closed handle

### Requirement: Line-Numbered INI Scan

`fun_config_for_each_ini_line(Config *config, FunConfigIniLineFn each, void *context)` SHALL stream the INI file in file order and invoke `each` once for every physical line reached before a NUL byte or the byte cap. Each `FunConfigIniLine` SHALL carry a 1-based `line` and a kind: ENTRY with parsed `key`, `value` and a `duplicate` flag for later occurrences of a key, or IGNORED with a reason. Returning `false` SHALL stop early successfully with the count including the stopping line.

#### Scenario: Mixed file yields entries and ignored lines in file order

- **WHEN** the INI file contains a comment, a blank line, `name = demo`, `dup = one`, `dup = two` and a malformed line
- **AND** `fun_config_for_each_ini_line()` is called with a visitor returning `true`
- **THEN** records arrive in file order with 1-based line numbers matching each physical line
- **AND** ENTRY records include both `dup` occurrences, the second marked `duplicate` and the first not
- **AND** the comment, blank and malformed lines are IGNORED records with their reasons

#### Scenario: Stop early

- **WHEN** the visitor returns `false` on the second record
- **THEN** no further records are delivered
- **AND** the call succeeds and its result value is `2`

#### Scenario: Reject NULL arguments

- **WHEN** `fun_config_for_each_ini_line()` is called with a NULL `Config` or a NULL visitor
- **THEN** it returns `ERROR_CODE_NULL_POINTER`

### Requirement: Line Scanner Reasons and Reader Parity

The line scanner SHALL classify IGNORED reasons as blank, comment, malformed (no `=`), empty key, key too long, value too long or line too long. ENTRY parsing and bounds SHALL follow the reader: trimmed/unquoted values, `CONFIG_INI_KEY_MAX`, `CONFIG_INI_VALUE_MAX`, the `CONFIG_INI_LINE_MAX` carry/resync rule, the `CONFIG_INI_MAX_BYTES` cap, CRLF as one ending and NUL ending the scan like EOF. Line numbers SHALL cover discarded, final whitespace-only and overlong unterminated lines.

#### Scenario: Ignored reasons distinguish valid ignorable lines

- **WHEN** the file contains a blank line, a CRLF-only blank line, an indented `; comment`, a line with no `=`, a line with an empty key and an overlong-key line
- **THEN** the blank lines are IGNORED as blank (a CRLF blank line is not malformed)
- **AND** the comment line is IGNORED as comment
- **AND** the remaining lines are IGNORED as malformed, empty key and key too long respectively

#### Scenario: Overlong value and overlong line reasons

- **WHEN** the file contains a value longer than `CONFIG_INI_VALUE_MAX` and a line longer than `CONFIG_INI_LINE_MAX`, followed by a valid entry
- **THEN** those lines are IGNORED as value too long and line too long
- **AND** the valid entry is reported with the line number following the discarded lines

#### Scenario: NUL ends the scan like EOF

- **WHEN** the file contains `first = 1\n` and a NUL byte followed by further lines
- **THEN** only the line before the NUL is reported
- **AND** no record is produced for bytes after the NUL

#### Scenario: Mid-line NUL yields the partial final line

- **WHEN** the file contains `first = 1\npartial = x` followed immediately by a NUL byte and then `\nsecond = 2\n`
- **THEN** line 1 is an ENTRY with key `first` and value `1`
- **AND** line 2 is an ENTRY with key `partial` and value `x` from the bytes before the NUL
- **AND** no record is produced for bytes after the NUL

#### Scenario: Final unterminated overlong line is reported

- **WHEN** the file ends with a line longer than `CONFIG_INI_LINE_MAX` and no trailing newline
- **THEN** that final line is reported as IGNORED with reason line too long and its 1-based line number

#### Scenario: Whitespace-only unterminated final line is blank

- **WHEN** the file contains exactly `"   "` with no newline
- **THEN** the scan reports one IGNORED BLANK record on line 1
- **AND** an empty file reports zero records instead

#### Scenario: Byte cap stops scanning

- **WHEN** the INI input totals more than `CONFIG_INI_MAX_BYTES`
- **THEN** bytes past the cap are not parsed
- **AND** no record starts at or after the cap

#### Scenario: Entry key and value follow reader parsing

- **WHEN** the file contains `  key\t=\t" quoted " `
- **THEN** the ENTRY has key `key` and value ` quoted ` (trimmed and unquoted)

#### Scenario: Duplicate flags are case-sensitive

- **WHEN** the file contains `Host = localhost`, `host = remote` and `Host = again` on separate lines
- **THEN** the first `Host` entry and the `host` entry are distinct keys and both have `duplicate` false
- **AND** the second `Host` entry has `duplicate` true

### Requirement: Line Scanner Lazy Open, Absence, Errors and Isolation

The line scanner SHALL NOT open the INI file during `fun_config_init()`. Each call SHALL lazily open the current captured path, treat missing, linked, non-regular or uncaptured paths as absent with zero records and success, close its handle on every return path, and report open, stream-setup, read, close or allocation errors without altering the Config's lazy stream, cache, sticky error or retired pointers. Record `key`/`value` pointers are valid only until the callback returns.

#### Scenario: Scanner opens lazily and reads the current file

- **WHEN** the INI file exists at initialization and is atomically replaced with different content before the first scan
- **THEN** initialization opened nothing
- **AND** the scan reports the replacement file's lines

#### Scenario: Missing, linked, non-regular or uncaptured path is absent

- **WHEN** the captured path is missing, a symbolic link, a directory or a FIFO, or no path was captured
- **THEN** the scan succeeds with zero records and does not block
- **AND** a linked destination or existing non-regular path is not modified

#### Scenario: Open or read failure is reported without touching lazy state

- **WHEN** the INI file exists but cannot be opened or read
- **THEN** the scan returns that error with the count of records delivered before the failure
- **AND** its handle is closed and the Config's lazy cache, stream position and sticky error are unchanged

#### Scenario: Stream setup failure closes the handle and is reported

- **WHEN** the INI file opens but stream setup fails
- **THEN** the scan closes the handle and returns the setup error
- **AND** the Config's lazy cache, stream position and sticky error are unchanged

#### Scenario: Duplicate tracking allocation failure is reported

- **WHEN** the scan-local duplicate map creation or key copy allocation fails, or map insertion fails with `ERROR_CODE_HASHMAP_FULL`
- **THEN** the scan stops and returns that exact allocation or hash-map error
- **AND** the result count equals the records delivered before the failing line
- **AND** the handle is closed and the Config's lazy state is unchanged

#### Scenario: Close failure is reported when no earlier error exists

- **WHEN** scanning succeeds or stops early and closing the scanner's handle fails
- **THEN** the scan returns that close error with the count of records already delivered
- **AND** when an earlier open, read or allocation error exists, that error takes precedence

#### Scenario: Scanner leaves retired INI pointers intact

- **WHEN** an in-place lazy reload has retired earlier INI key and value buffers and a previously returned pointer to them was captured
- **AND** `fun_config_for_each_ini_line()` scans the file
- **THEN** the retired key and value bytes at the captured pointers still equal the old strings until `fun_config_destroy()`
- **AND** the Config's lazy cache, stream position and sticky error are unchanged

#### Scenario: Record strings copied in the callback survive

- **WHEN** the visitor copies a record's `key` and `value` during the callback while scanning continues to later records
- **THEN** the copies still equal the original key and value after the scan returns

### Requirement: INI Validation Issues

`fun_config_validate_ini(Config *config, FunConfigIniIssueFn each, void *context)` SHALL report, in file order with 1-based line numbers, every duplicate key on each later occurrence with its `key` and every problem ignored line: malformed, empty key, key too long, value too long or line too long. Blank and comment lines SHALL NOT be issues. Returning `false` SHALL stop early successfully with the count including the stopping issue; NULL arguments return `ERROR_CODE_NULL_POINTER`.

#### Scenario: Validation reports duplicate and problem lines in order

- **WHEN** the file contains `dup = one`, a comment, a blank line, `dup = two`, a malformed line and a line with an overlong value
- **AND** `fun_config_validate_ini()` is called with a visitor returning `true`
- **THEN** issues are duplicate key on the second `dup` line, malformed line and value too long with their 1-based line numbers
- **AND** the comment and blank line produce no issue
- **AND** the duplicate issue carries key `dup` so the caller can format `fun.ini:<line>: ...`

#### Scenario: Clean file has no issues

- **WHEN** the file contains only comments, blank lines and unique within-bounds entries
- **THEN** `fun_config_validate_ini()` succeeds with zero issues and never invokes the visitor

#### Scenario: Third duplicate is reported again

- **WHEN** the file contains `k = 1`, `k = 2` and `k = 3` on separate lines
- **THEN** duplicate-key issues are reported for both the second and third occurrences with their own line numbers

#### Scenario: Validation early stop

- **WHEN** the visitor returns `false` on the first issue
- **THEN** no further issues are delivered and the result value is `1`

#### Scenario: Validation rejects NULL arguments

- **WHEN** `fun_config_validate_ini()` is called with a NULL `Config` or NULL visitor
- **THEN** it returns `ERROR_CODE_NULL_POINTER`

### Requirement: INI Validation Errors, Isolation and Lifetime

`fun_config_validate_ini()` SHALL use the scanner's lazy open, absence, handle closing and read-only isolation without altering the Config's lazy stream, cache, sticky error or retired pointers. Missing, linked, non-regular or uncaptured paths yield zero issues and success; open, setup, read, close or allocation errors pass through unchanged with the count of issues delivered before the error. `FunConfigIniIssue.key` is valid only until the callback returns.

#### Scenario: Validation reports scan failure after delivered issues

- **WHEN** the INI file becomes unreadable or the scan fails mid-file after one issue was delivered
- **THEN** `fun_config_validate_ini()` returns that error with result count `1`
- **AND** the handle is closed and the Config's lazy cache, stream position and sticky error are unchanged

#### Scenario: Validation absent paths

- **WHEN** the captured path is missing, a symbolic link, a directory or a FIFO, or no path was captured
- **THEN** validation succeeds with zero issues and invokes no visitor

#### Scenario: Validation open failure passes through

- **WHEN** the INI file exists but cannot be opened
- **THEN** validation returns that open error with zero issues

#### Scenario: Validation stream setup failure passes through

- **WHEN** the INI file opens but stream setup fails
- **THEN** validation returns that setup error with zero issues
- **AND** the handle is closed and the Config's lazy state is unchanged

#### Scenario: Validation close failure passes through

- **WHEN** validation succeeds or stops early and closing the scanner's handle fails
- **THEN** validation returns that close error with the count of issues already delivered
- **AND** when an earlier open, read or allocation error exists, that error takes precedence

#### Scenario: Validation issue key copy survives

- **WHEN** the visitor receives a duplicate-key issue, copies `issue.key` into its own storage during the callback, and validation continues to later issues
- **THEN** the copied key still equals the repeated key after the callback returns and after validation finishes

#### Scenario: Validation leaves retired INI pointers intact

- **WHEN** an in-place lazy reload has retired earlier INI key and value buffers and a previously returned pointer to them was captured
- **AND** `fun_config_validate_ini()` validates the file
- **THEN** the retired key and value bytes at the captured pointers still equal the old strings until `fun_config_destroy()`
- **AND** the Config's lazy cache, stream position and sticky error are unchanged

### Requirement: Windows executable directory is returned as UTF-8

On Windows, the executable-directory lookup SHALL obtain the running
executable path through the Unicode (`GetModuleFileNameW`) API, strip the
filename and last separator in UTF-16, and convert the resulting directory to
UTF-8 with `WideCharToMultiByte(CP_UTF8, ...)`. A directory path containing
non-ASCII characters SHALL be returned as its UTF-8 bytes, not transcoded
through the active ANSI code page.

#### Scenario: Non-ASCII executable directory returns UTF-8

- **WHEN** the executable runs from a directory whose path contains non-ASCII
  characters, such as `café-日本`
- **THEN** the executable-directory lookup SHALL succeed
- **AND** the returned directory SHALL contain the exact UTF-8 bytes of that
  directory path

### Requirement: Windows executable directory preserves strip and buffer semantics

The Windows lookup SHALL strip the filename at the last `\` or `/` in UTF-16
without including that separator. It SHALL return `-1` for a NULL buffer, a
`buf_size` less than 2 or greater than `0x7FFFFFFF`, a path-query or
conversion failure, or a UTF-8 result (including the terminating NUL) that
does not fit `buf_size`, without truncating the path or writing a partial
result.

#### Scenario: Filename stripped at the last separator

- **WHEN** the executable path is `C:\dir\sub\app.exe`
- **THEN** the returned directory SHALL be `C:\dir\sub`

#### Scenario: Buffer too small fails without truncation

- **WHEN** `buf_size` cannot hold the complete UTF-8 directory path plus its
  terminating NUL, including `buf_size` equal to the UTF-8 path length
  excluding the NUL
- **THEN** the lookup SHALL return `-1`
- **AND** the output buffer SHALL NOT receive a truncated path or be modified
  from its prior contents

#### Scenario: Invalid arguments fail

- **WHEN** the output buffer is NULL or `buf_size` is 0, 1 or greater than
  `0x7FFFFFFF`
- **THEN** the lookup SHALL return `-1`

### Requirement: Non-ASCII Windows executable directory loads its INI file

When the Windows executable resides in a directory whose path contains
non-ASCII characters and `{app_name}.ini` exists beside it, the config module
SHALL build the INI path from the UTF-8 executable directory and load that INI
as the lowest-priority cascade source, instead of treating the INI as absent
because the directory was returned as mojibake.

#### Scenario: INI beside an executable in a non-ASCII directory is loaded

- **WHEN** on Windows the test executable is located in a short directory whose
  path contains non-ASCII UTF-8 characters, such as `café-日本`
- **AND** `uapp.ini` (`{app_name}.ini` for app name `uapp`) in that directory
  contains `greeting = hello`
- **AND** `fun_config_init` is called from that executable for app name `uapp`
- **THEN** initialization SHALL succeed
- **AND** `fun_config_get_string(config, "greeting")` SHALL return `hello`
- **AND** `config.ini_path_valid` SHALL be true and `config.ini_path_buf`
  SHALL contain the UTF-8 directory path and `uapp.ini`

## Constraints

- Load succeeds unless the app name is invalid, a source fails (INI read, env identity lookup, CLI parse), or memory allocation fails.
- INI file parsing errors skip malformed lines rather than failing entire load
- Keys use dotted notation for hierarchy (database.host, not [database] host)
- Environment variable names are uppercase with underscores (MYAPP_DATABASE_HOST)
- CLI arguments use --config:key=value format
- Boolean parsing accepts: true/false, 1/0, yes/no (case-insensitive)
- Integer parsing accepts decimal integers (no hex or octal in v1)
- All memory allocated by config module must be freed by fun_config_destroy
