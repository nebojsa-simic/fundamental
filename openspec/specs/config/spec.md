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
The config module SHALL provide function to cleanup and free configuration resources.

#### Scenario: Destroy valid config
- **WHEN** fun_config_destroy(config) is called with valid config
- **THEN** all internal memory is freed
- **AND** INI file contents are released
- **AND** function returns SUCCESS

#### Scenario: Destroy NULL config
- **WHEN** fun_config_destroy is called with NULL config
- **THEN** function returns error or no-op gracefully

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
The config module SHALL resolve configuration identically across all
supported platforms: the same cascade priority, the same keys, and the
same values, except for the platform deviations in environment-variable
resolution recorded below. How a platform obtains the process environment
SHALL NOT otherwise change caller-visible results.

#### Scenario: Same cascade behavior on Windows and Linux
- **WHEN** same configuration is provided via CLI, env, and INI
- **AND** application runs on Windows
- **AND** application runs on Linux
- **THEN** cascade priority produces identical results on both platforms

#### Scenario: Platform-specific environment access
- **WHEN** environment variable is accessed
- **THEN** Windows reads it through `GetEnvironmentVariableA()` when no startup environment vector was captured
- **AND** Linux reads the startup environment vector when one was captured, otherwise `/proc/self/environ`
- **AND** the caller sees the same key and value on both platforms unless one of the recorded deviations applies

#### Scenario: Known deviation for blocks beyond the Linux fallback capacity
- **WHEN** the Linux fallback is in use and the process environment block is larger than 64 KiB
- **THEN** a name whose `name=` text lies past the first 64 KiB is not found, where Windows would find it
- **AND** a value that continues past the first 64 KiB is returned truncated to that prefix, where Windows returns the whole value
- **AND** this divergence is recorded, not changed, by this capability

#### Scenario: Known deviation for values longer than the caller's buffer
- **WHEN** both platforms use their no-`envp` fallback and the resolved value does not fit the caller's buffer
- **THEN** Linux copies the prefix that fits and reports success
- **AND** Windows reports "not found"
- **AND** this divergence is recorded, not changed, by this capability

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

A failed write SHALL be reported with a non-zero code that distinguishes a missing or unreadable INI file, a file or rewritten result that exceeds the module's rewrite cap, and a write-time failure of the size query or the platform write. The module SHALL NOT create an INI file that does not exist, and every failure detected before the platform write SHALL leave the file byte-identical.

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

- **WHEN** the INI file is larger than the module's 64 KiB rewrite cap
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE`
- **AND** the file is byte-identical

#### Scenario: Result would exceed the module buffer

- **WHEN** the rewritten file would be larger than the module's 64 KiB rewrite cap, for example because the new value is very long
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE`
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

### Requirement: Environment Fallback Memory Safety
When no startup environment vector has been captured
(`fun_arch_set_envp(NULL)`), the Linux `fun_platform_env_lookup()` SHALL
read `/proc/self/environ` through a buffer strictly larger than the
number of bytes it requests from `fun_platform_read_text_file()`, so the
terminating NUL always lands inside that buffer. No byte outside the
buffer SHALL be written for any environment block size.

#### Scenario: Environment block at the fallback capacity
- **WHEN** the process environment block is 64 KiB or larger
- **AND** `fun_arch_set_envp(NULL)` is in effect
- **AND** `fun_platform_env_lookup()` resolves a variable declared inside the first 64 KiB of the block
- **THEN** the lookup succeeds and returns that variable's value, truncated at the cap if the value continues past it
- **AND** the read limit requested from `fun_platform_read_text_file()` is smaller than the buffer's size

### Requirement: Fallback Truncation at the Capacity
The Linux environment fallback SHALL read at most the first 64 KiB of the
process environment block. A variable whose complete `name=` text does
not lie entirely inside that prefix SHALL be reported as "not found"; a
variable whose `name=` lies inside the prefix but whose value continues
past it SHALL return the value prefix that fits inside the cap and the
caller's buffer. The call SHALL complete normally in both cases. This
truncation is existing behavior that the memory-safety fix preserves.

#### Scenario: Variable beyond the fallback capacity
- **WHEN** the process environment block is larger than 64 KiB
- **AND** `fun_arch_set_envp(NULL)` is in effect
- **AND** the requested variable name first occurs entirely after the first 64 KiB of the block
- **THEN** the lookup reports "not found"
- **AND** the call completes without writing outside the fallback buffer

#### Scenario: Name straddling the capacity
- **WHEN** the requested variable name starts inside the first 64 KiB of a larger block but its `=` separator lies beyond the first 64 KiB
- **THEN** the lookup reports "not found", because the truncated prefix cannot equal a complete `name=` prefix
- **AND** the call completes without writing outside the fallback buffer

#### Scenario: Value straddling the capacity
- **WHEN** a variable's name and `=` lie inside the first 64 KiB of a larger block but its value continues past the first 64 KiB
- **THEN** the lookup succeeds and returns the value prefix that fits inside the cap and the caller's buffer
- **AND** the call completes without writing outside the fallback buffer

#### Scenario: Small environment blocks are unaffected
- **WHEN** the process environment block is smaller than 64 KiB and contains exactly `MYAPP_EXAMPLE=example`
- **AND** `fun_arch_set_envp(NULL)` is in effect
- **THEN** `fun_platform_env_lookup("MYAPP_EXAMPLE", ...)` succeeds and returns `example`
- **AND** a lookup for a name absent from the block reports "not found"

### Requirement: INI Target Must Be a Regular File
Config INI reads, size queries and writes SHALL operate only on regular
files reached without following a symbolic link. A symbolic link,
directory, FIFO, socket or device at the INI path SHALL be treated as
absent for reads and as a write failure for writes, and SHALL never block
the caller.

#### Scenario: Symlinked INI is ignored
- **WHEN** `{executable_dir}/{app_name}.ini` is a symbolic link to a readable file
- **AND** a config is loaded
- **THEN** the linked file's content is not parsed
- **AND** `fun_config_set_ini()` does not write through the link

#### Scenario: Non-regular INI does not block
- **WHEN** the INI path is a FIFO with no reader
- **AND** a config is loaded or `fun_config_set_ini()` is called
- **THEN** the call returns without blocking
- **AND** the load treats the INI source as absent

#### Scenario: Size query rejects a directory
- **WHEN** the INI path resolves to a directory
- **THEN** `fun_config_set_ini()` reports `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** never a size derived from `lseek()` on the directory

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

### Requirement: Uncapped Eager INI Loading

The config module SHALL load the INI file eagerly and without a size cap, through
the file-handle and stream APIs, without probing the path with `stat`, without an
`lseek` size probe, and without comparing the bytes read against a pre-read file
size. A missing INI file SHALL NOT be an error and SHALL yield zero INI pairs; an
open or read failure SHALL instead be reported as an initialization failure.

#### Scenario: INI file larger than the previous cap loads fully

- **WHEN** the INI file is larger than 64 KiB but within `CONFIG_INI_MAX_BYTES`
- **THEN** every parseable entry is loaded
- **AND** no entry is silently dropped for exceeding a 64 KiB window

#### Scenario: Missing INI file

- **WHEN** the INI file does not exist
- **THEN** initialization succeeds with zero INI pairs
- **AND** configuration still comes from the CLI and environment sources

#### Scenario: Open or read failure

- **WHEN** the INI file exists but cannot be opened or read, for example because
  of a permission denial or a refused platform I/O ring under seccomp or
  pre-22000 Windows
- **THEN** initialization reports a failure
- **AND** startup keeps that config failure non-fatal

#### Scenario: Reading uses the handle, not a size probe

- **WHEN** the INI file is loaded
- **THEN** the file is read through the file-handle/stream APIs
- **AND** no `stat`/`lseek`/size-mismatch check precedes or follows the read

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

When an INI file contains the same key more than once, the config module SHALL
silently keep the first value and ignore later occurrences, reporting no error,
logging nothing and invoking no callback. The write path
(`fun_config_set_ini`) retains its last-occurrence rewrite, so a value written to
a duplicated key may not read back until the earlier duplicate is removed; this
write/read asymmetry is the retained contract, reconciled by the deferred
streaming/atomic writer (Slice 6).

#### Scenario: First occurrence wins

- **WHEN** the INI file contains `key = first` followed later by `key = second`
- **THEN** `fun_config_get_string` returns `first`
- **AND** no error is reported

### Requirement: Exact Key Matching for Writes

The config module SHALL match a `fun_config_set_ini` key only when the line's key
equals the requested key byte for byte after trimming the line's leading
whitespace and the key's trailing whitespace. A key that another key has as a
prefix SHALL NOT match that other key. The last matching line SHALL be rewritten
even though the reader keeps the first duplicate (Duplicate INI Keys Keep the
First Value), reconciled by the deferred streaming/atomic writer (Slice 6).

#### Scenario: Prefix key is not matched

- **WHEN** the file contains `fundamental_extra = keep` and no line for `fundamental`
- **AND** `fun_config_set_ini(config, "fundamental", "v2")` is called
- **THEN** the `fundamental_extra` line is unchanged
- **AND** a new `fundamental` line is appended

#### Scenario: Only the last duplicate line is rewritten

- **WHEN** the file contains `k = 1` followed later by `k = 2`
- **AND** `fun_config_set_ini(config, "k", "9")` is called
- **THEN** the later line becomes `k = 9`
- **AND** the earlier `k = 1` line remains byte-identical
- **AND** the reader still returns the first value `1` until the earlier
  duplicate is removed

#### Scenario: Keys are case-sensitive

- **WHEN** the file contains `Host = localhost` and no line for `host`
- **AND** `fun_config_set_ini(config, "host", "remote")` is called
- **THEN** `Host = localhost` is unchanged
- **AND** a new `host` line is appended

## Constraints

- Load operation always succeeds unless app_name is NULL or memory allocation fails
- INI file parsing errors skip malformed lines rather than failing entire load
- Keys use dotted notation for hierarchy (database.host, not [database] host)
- Environment variable names are uppercase with underscores (MYAPP_DATABASE_HOST)
- CLI arguments use --config:key=value format
- Boolean parsing accepts: true/false, 1/0, yes/no (case-insensitive)
- Integer parsing accepts decimal integers (no hex or octal in v1)
- All memory allocated by config module must be freed by fun_config_destroy
