# Spec Delta: config

## ADDED Requirements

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
