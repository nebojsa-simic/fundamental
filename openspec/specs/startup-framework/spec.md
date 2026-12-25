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
