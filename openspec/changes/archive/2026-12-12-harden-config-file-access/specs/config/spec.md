# Spec Delta

## ADDED Requirements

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