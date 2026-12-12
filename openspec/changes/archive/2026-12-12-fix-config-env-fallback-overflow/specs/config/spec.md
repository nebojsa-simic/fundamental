# Spec Delta

## MODIFIED Requirements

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

## ADDED Requirements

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