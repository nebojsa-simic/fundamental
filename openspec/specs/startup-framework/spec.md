# startup-framework Specification

## Purpose
Centralized startup dispatcher that runs registered initialization handlers in phase order.

## Requirements

### Requirement: Initialization Phases

The system SHALL define numbered initialization phases that determine execution order.

#### Scenario: Phase ordering

- **WHEN** phases are defined
- **THEN** lower-numbered phases SHALL execute before higher-numbered phases

#### Scenario: Phase 1 - Platform

- **WHEN** startup begins
- **THEN** phase 1 (platform) SHALL initialize first

#### Scenario: Phase 4 - Config

- **WHEN** startup reaches phase 4
- **THEN** the global config SHALL initialize from the resolved application
  identity (environment, then program name, then none); failure SHALL be
  non-fatal, so startup continues with defaults

#### Scenario: Phase 5 - Logging

- **WHEN** startup reaches phase 5
- **THEN** logging SHALL initialize after config (can read `[logging]` section)

#### Scenario: Phase 6 - Network

- **WHEN** startup reaches phase 6
- **THEN** network SHALL initialize after config (can read `[network]` section)

### Requirement: Module Registration

Modules SHALL register their initialization functions with the startup dispatcher.

#### Scenario: Registration via macro
- **WHEN** a module needs initialization
- **THEN** it SHALL use `FUNDAMENTAL_STARTUP_REGISTER(phase, function)` macro

#### Scenario: Static registration
- **WHEN** the program is compiled
- **THEN** all init functions SHALL be in a static array (no dynamic registration)

### Requirement: Fail Fast on Error

If any initialization phase fails, the system SHALL abort immediately.

#### Scenario: Platform init failure
- **WHEN** `fun_platform_init()` returns error
- **THEN** the system SHALL print diagnostic and abort (not continue to other phases)

#### Scenario: Config init failure
- **WHEN** config loading fails
- **THEN** the system SHALL use defaults and continue (config failure is non-fatal)

#### Scenario: Logging init failure
- **WHEN** logging initialization fails
- **THEN** the system SHALL continue without logging (logging failure is non-fatal)

### Requirement: Optional Startup Diagnostics

The system SHALL provide compile-time verbose output for debugging startup sequence.

#### Scenario: Verbose mode enabled
- **WHEN** compiled with `-DFUNDAMENTAL_STARTUP_VERBOSE=1`
- **THEN** each phase SHALL print its name before executing

#### Scenario: Verbose mode disabled
- **WHEN** compiled without `FUNDAMENTAL_STARTUP_VERBOSE`
- **THEN** startup SHALL be silent (no diagnostic output)

### Requirement: No Circular Dependencies

The system SHALL prevent circular dependencies between modules during initialization.

#### Scenario: Config does not use logging
- **WHEN** config module initializes (phase 4)
- **THEN** it SHALL NOT call any logging functions (logging not yet initialized)

#### Scenario: Logging uses config
- **WHEN** logging module initializes (phase 5)
- **THEN** it MAY read config values (config already initialized)

### Requirement: Startup Dispatcher with Arguments

The system SHALL provide a centralized startup initialization function
`fun_startup_run(int argc, const char **argv)` that executes all module
initializers in a defined order. The freestanding arch entry points (`_start_c`
on Linux, `mainCRTStartup` on Windows) SHALL invoke it through a weak reference
so a binary that does not link the startup unit is unaffected, and a hosted
`__main()` SHALL invoke `fun_startup_run(0, NULL)`.

#### Scenario: Entry point invokes the dispatcher through a weak reference

- **WHEN** the program starts in a freestanding build
- **THEN** the arch entry point SHALL call `fun_startup_run(argc, argv)` through
  a weak symbol, guarded so a NULL (unlinked) reference is skipped, before
  invoking the program's `main`

#### Scenario: Weak reference is skipped when startup is not linked

- **WHEN** a binary does not link the startup unit, so the weak symbol resolves
  to NULL
- **THEN** the entry point SHALL skip the call
- **AND** the program SHALL run exactly as if startup were absent

#### Scenario: Hosted __main invokes with no arguments

- **WHEN** a hosted build runs and `__main()` is called
- **THEN** `fun_startup_run(0, NULL)` SHALL be called
- **AND** identity resolution SHALL still try `FUNDAMENTAL_APP_NAME` first, using
  it when set, and SHALL fall through to "no identity" only when the variable is
  unset and no `argv[0]` is available

#### Scenario: Arguments reach the config phase

- **WHEN** `fun_startup_run(argc, argv)` is called
- **THEN** `argc` and `argv` are forwarded to `fun_config_init` during phase 4,
  so command-line configuration and application identity can be read

#### Scenario: Controlled initialization order

- **WHEN** multiple modules require initialization
- **THEN** they SHALL execute in the defined phase order (platform → memory → filesystem → config → logging → network)

#### Scenario: Single execution guarantee

- **WHEN** the program starts
- **THEN** each initialization function SHALL execute exactly once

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
