# Spec Delta

## MODIFIED Requirements

### Requirement: Environment Fallback Memory Safety
When no startup environment vector has been captured
(`fun_arch_set_envp(NULL)`), the Linux `fun_platform_env_lookup()` SHALL read
`/proc/self/environ` with a raw `read` syscall into a buffer strictly larger
than the number of bytes it requests, so the terminating NUL always lands
inside that buffer. No byte outside the buffer SHALL be written for any
environment block size.

#### Scenario: Environment block at the fallback capacity
- **WHEN** the process environment block is 64 KiB or larger
- **AND** `fun_arch_set_envp(NULL)` is in effect
- **AND** `fun_platform_env_lookup()` resolves a variable declared inside the first 64 KiB of the block
- **THEN** the lookup succeeds and returns that variable's value, truncated at the cap if the value continues past it
- **AND** the number of bytes requested by the raw `read` is smaller than the buffer's size