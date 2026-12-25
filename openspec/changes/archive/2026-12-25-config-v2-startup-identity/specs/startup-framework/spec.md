# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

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

## REMOVED Requirements

### Requirement: Centralized Startup Dispatcher

**Reason**: `fun_startup_run` now takes `argc`/`argv` and is invoked through a
weak reference from the arch entry points (`_start_c` / `mainCRTStartup`), with
hosted `__main()` kept as a no-argument shim. The old requirement's
`__main()`-centred description is superseded by "Startup Dispatcher with
Arguments".

**Migration**: Callers of `fun_startup_run()` pass `argc`/`argv`; hosted
consumers that relied on `__main` keep auto-startup through
`fun_startup_run(0, NULL)`.