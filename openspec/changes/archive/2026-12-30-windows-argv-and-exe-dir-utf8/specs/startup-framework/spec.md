# Spec Delta: startup-framework

## ADDED Requirements

### Requirement: Windows startup parses argv[0] without surrounding quotes

On Windows, the arch startup entry point SHALL parse the first command-line
token as `argv[0]`: a token beginning with `"` SHALL have that opening quote
stripped and SHALL end at the next `"` with backslashes treated as literal
characters (no escape processing); an unquoted token SHALL end at the first
space or tab. The returned `argv[0]` SHALL NOT contain the opening quote.

#### Scenario: Quoted executable path with spaces and backslashes

- **WHEN** the executable is invoked with a quoted program path containing
  spaces and backslashes, such as `"C:\dir with space\probe.exe"`
- **THEN** `argv[0]` SHALL be `C:\dir with space\probe.exe` with every
  backslash preserved and the surrounding quotes stripped
- **AND** the arguments following the closing quote SHALL be parsed normally

#### Scenario: Unquoted executable path

- **WHEN** the command line begins with an unquoted program path followed by
  whitespace and arguments
- **THEN** `argv[0]` SHALL end at the first space or tab
- **AND** the remaining text SHALL be parsed as arguments

### Requirement: Windows startup parses arguments per MSVC CRT quoting rules

After `argv[0]`, Windows arch startup SHALL parse the remaining command line
into whitespace-separated arguments using MSVC CRT rules: quotes are delimiters
and are stripped; `2n` backslashes before `"` yield `n` backslashes and toggle
quoting; `2n+1` backslashes before `"` yield `n` backslashes plus a literal
`"`; other backslashes are literal; `""` yields an empty argument.

#### Scenario: Quoted argument containing spaces

- **WHEN** the command line is `prog "hello world"`
- **THEN** `argc` SHALL be exactly 2
- **AND** `argv[0]` SHALL be `prog` and `argv[1]` SHALL be `hello world` with
  no quote characters

#### Scenario: Empty quoted argument

- **WHEN** the command line contains `""` as an argument
- **THEN** an empty argv entry SHALL be produced at that position
- **AND** the empty argument SHALL NOT become a literal `"`

#### Scenario: Embedded quotes and backslash runs

- **WHEN** a quoted argument contains `a\"b` or `a\\\"b`
- **THEN** the parsed arguments SHALL be `a"b` and `a\"b` respectively
- **AND** backslash runs before ordinary characters SHALL be preserved unchanged

#### Scenario: Even backslash run before the closing quote

- **WHEN** the command line contains a quoted argument with an even `2n`
  backslash run before its closing quote, such as `"C:\dir with space\\"`
  (`n = 1`)
- **THEN** the parsed argument SHALL be `C:\dir with space\` with `n`
  backslashes
- **AND** the following quote SHALL close (toggle out of quoting) the argument

#### Scenario: Odd backslash run before a quote yields a literal quote

- **WHEN** the command line contains a quoted argument with an odd `2n+1`
  backslash run before a `"`, such as `"a\"b"` (`n = 0` for the escaped
  quote)
- **THEN** the parsed argument SHALL be `a"b`
- **AND** that quote SHALL be a literal quote and SHALL NOT close the argument

#### Scenario: Multiple quoted and unquoted arguments

- **WHEN** the command line mixes quoted and unquoted tokens, tabs and spaces
- **THEN** every argument SHALL be produced in order with its exact decoded
  value per MSVC rules and no quoting delimiter retained

### Requirement: Windows startup delivers parsed arguments to startup and cli_main

The Windows arch startup entry point SHALL pass the same parsed `argc`/`argv`
to `fun_startup_run` (when the startup unit is linked) and to `cli_main`.
Parsing SHALL operate in place on the command-line buffer without C runtime
functions or dynamic allocation so freestanding builds continue to link, and
SHALL preserve the existing capacity of at most 63 argv entries (`argv[0]`
plus 62 arguments, with `argv[63]` NULL).

#### Scenario: Parsed arguments reach both consumers

- **WHEN** a freestanding Windows binary linked with arch startup defines a
  strong `fun_startup_run` implementation and is launched with quoted and
  empty arguments
- **THEN** `cli_main` SHALL receive the normalized argv entries
- **AND** the linked `fun_startup_run` implementation SHALL receive the same
  `argc` and `argv` values as `cli_main`

#### Scenario: Fixed argument capacity is preserved

- **WHEN** the program is launched with more than 62 arguments after the
  program name, within the Windows command-line length limit
- **THEN** `argc` SHALL be 63
- **AND** `argv[0]` SHALL be the program name and `argv[1..62]` SHALL be the
  first 62 arguments
- **AND** `argv[63]` SHALL be NULL and remaining command-line tokens SHALL be
  ignored

#### Scenario: Freestanding startup still links without libc

- **WHEN** a Windows binary is built with `-nostdlib -ffreestanding` and the
  arch startup unit
- **THEN** the link SHALL succeed without resolving command-line parsing to
  libc functions
- **AND** the binary SHALL parse and deliver its arguments normally
