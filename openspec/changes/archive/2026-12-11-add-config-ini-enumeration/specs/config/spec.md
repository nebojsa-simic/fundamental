# Spec Delta

## ADDED Requirements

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
- **AND** a duplicate key is visited once with its last value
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