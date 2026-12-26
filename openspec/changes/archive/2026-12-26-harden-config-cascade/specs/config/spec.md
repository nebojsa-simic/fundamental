# Spec Delta

## MODIFIED Requirements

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

## REMOVED Requirements

### Requirement: Fallback Truncation at the Capacity
**Reason**: The Linux fallback now streams the whole environment block through a
fixed-size chunk buffer; the 64 KiB cap and its prefix/not-found truncation
behavior are removed.

**Migration**: No caller API changes. Variables past 64 KiB and values crossing
that boundary now resolve to their complete values instead of reporting not
found or returning a prefix.

## ADDED Requirements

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
