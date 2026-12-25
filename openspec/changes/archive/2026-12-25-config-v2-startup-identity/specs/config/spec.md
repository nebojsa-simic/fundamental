# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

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

## REMOVED Requirements

### Requirement: Config Load with App Name

**Reason**: Replaced by the caller-owned async `fun_config_init` entrypoint and
the application-identity resolution requirement above.

**Migration**: Callers initialise their own `Config` with `fun_config_init` and
destroy it with `fun_config_destroy`, instead of receiving a `ConfigResult` from
`fun_config_load`.

### Requirement: Exact Key Matching

**Reason**: Renamed scenario and clarified that the write path rewrites the last
matching line while the reader keeps the first duplicate; the rewritten content
lives under "Exact Key Matching for Writes".

**Migration**: No API change; the `fun_config_set_ini` matching contract is
unchanged and described by "Exact Key Matching for Writes".