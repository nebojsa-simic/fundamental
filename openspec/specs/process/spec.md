# Process Module Specification
## Purpose
Process module provides functions to spawn, monitor, terminate, and free external processes. Process spawning is decoupled from the async module; `AsyncResult` is a pure future primitive with no knowledge of processes.

## Requirements

### Requirement: Process can be spawned asynchronously
The system SHALL provide `fun_process_spawn` in the `process` module that launches an external process and returns an `AsyncResult`. The caller SHALL provide a `ProcessResult *` to receive all process output.

#### Scenario: Spawn returns immediately with async handle
- **WHEN** `fun_process_spawn` is called with a valid executable, arguments, and a non-NULL `ProcessResult *`
- **THEN** the function SHALL return immediately with an `AsyncResult` in `ASYNC_PENDING` state
- **AND** `out->_handle` SHALL be set to the OS process handle immediately (before await)

#### Scenario: Process output written on completion
- **WHEN** `fun_async_await` completes on a spawn result without error
- **THEN** `out->stdout_length` SHALL contain the number of bytes written to `out->stdout_data`
- **AND** `out->stderr_length` SHALL contain the number of bytes written to `out->stderr_data`
- **AND** `out->exit_code` SHALL contain the process exit code

#### Scenario: Output truncated when buffer capacity exceeded
- **WHEN** a process produces more stdout bytes than `out->stdout_capacity`
- **THEN** the library SHALL write at most `out->stdout_capacity` bytes and set `out->stdout_length` to `out->stdout_capacity`

### Requirement: ProcessResult is a caller-allocated output type
The system SHALL define `ProcessResult` with pointer+capacity+length fields for stdout and stderr. The caller sets buffer pointers and capacities before spawning; the library fills lengths and exit code on completion.

#### Scenario: Caller initialises stdout buffer before spawn
- **WHEN** a caller sets `out->stdout_data` to a buffer pointer and `out->stdout_capacity` to its size before calling `fun_process_spawn`
- **THEN** the library SHALL write captured stdout into that buffer on completion

#### Scenario: Caller initialises stderr buffer before spawn
- **WHEN** a caller sets `out->stderr_data` to a buffer pointer and `out->stderr_capacity` to its size before calling `fun_process_spawn`
- **THEN** the library SHALL write captured stderr into that buffer on completion

### Requirement: Running process can be terminated
The system SHALL provide `fun_process_terminate` that accepts a `ProcessResult *` and forcefully terminates the associated process.

#### Scenario: Terminate kills running process
- **WHEN** `fun_process_terminate` is called on a `ProcessResult` whose process is still running
- **THEN** the process SHALL be terminated and subsequent `fun_async_await` SHALL complete

#### Scenario: Terminate on already-completed process returns no error
- **WHEN** `fun_process_terminate` is called after the process has already exited
- **THEN** the function SHALL return a result with no error

### Requirement: Process resources can be freed
The system SHALL provide `fun_process_free` that accepts a `ProcessResult *` and releases all OS handles associated with the process.

#### Scenario: Free releases OS handles after completion
- **WHEN** `fun_process_free` is called after `fun_async_await` completes
- **THEN** all OS handles held in `_handle` SHALL be released and no resources SHALL be leaked

### Requirement: Process accessors are replaced by direct field access
The process module SHALL NOT provide `fun_process_get_stdout`, `fun_process_get_stderr`, `fun_process_get_exit_code`, or `fun_async_result_get_process`. Callers access process output directly via `ProcessResult` fields.

#### Scenario: stdout accessed via field after completion
- **WHEN** a caller needs captured stdout after spawn completes
- **THEN** the caller SHALL read `out->stdout_data[0 .. out->stdout_length]` directly

#### Scenario: exit code accessed via field after completion
- **WHEN** a caller needs the exit code after spawn completes
- **THEN** the caller SHALL read `out->exit_code` directly

### Requirement: Spawned arguments are delivered verbatim as individual argv entries

For `i >= 1`, `fun_process_spawn` SHALL deliver `args[i]` as one `argv[i]`
entry matching POSIX `execve` on all platforms: byte-exact for ASCII and
characters representable in the Windows ANSI code page used by
`CreateProcessA` (Linux passes raw bytes; Windows non-ASCII conversion is out
of scope). `args[0]` is the program name and SHALL NOT be delivered as an
argument; child `argv[0]` is platform-defined (executable token on Windows,
`args[0]` on Linux).

#### Scenario: Arguments with spaces, quotes and trailing backslashes round-trip

- **WHEN** `fun_process_spawn` is called with ASCII arguments containing
  spaces, embedded `"` characters, backslash runs before quotes, trailing
  backslashes and an empty string
- **THEN** the child SHALL report one argv entry per supplied argument with
  the exact original bytes and no extra or missing entries

#### Scenario: Empty argument is delivered as one entry

- **WHEN** one of the arguments is the empty string `""`
- **THEN** the child SHALL receive an empty argv entry at that argument's
  position and the argument count SHALL include it

#### Scenario: Arguments without whitespace or quotes are unchanged

- **WHEN** an argument contains `@`, `=`, `&`, `;`, `(` or `)` without spaces,
  tabs or quotes
- **THEN** the child SHALL receive the argument bytes unchanged

#### Scenario: Program name argument is not delivered as an argument

- **WHEN** `fun_process_spawn` is called with `args` containing a program
  name at index 0 followed by one argument
- **THEN** the child SHALL receive exactly one argument matching `args[1]` at
  `argv[1]`
- **AND** `args[0]` SHALL NOT appear in `argv[1..]`
- **AND** child `argv[0]` SHALL be platform-defined

#### Scenario: NULL arguments array means no arguments

- **WHEN** `fun_process_spawn` is called with `args == NULL`
- **THEN** the child SHALL start normally and receive zero arguments
  (`argv[1..]` empty)

#### Scenario: POSIX parity for the argument corpus

- **WHEN** the same ASCII argument corpus is passed to `fun_process_spawn` on
  Linux
- **THEN** the child SHALL report the same argument entries as on Windows

### Requirement: Windows spawn quotes and escapes arguments per MSVC CRT rules

On Windows, `fun_process_spawn` SHALL always quote the executable token in
double quotes (as today) and quote/escape each argument (`args[i]`,
`i >= 1`) so an MSVC CRT child parses them verbatim: quote an empty argument
or one containing space, tab or `"`; leave other arguments unquoted; emit
`2n+1` backslashes followed by `"` for `n` backslashes immediately before a
quote (so a literal quote is `\"`); emit `2n` backslashes before the closing
quote for `n` trailing backslashes.

#### Scenario: Spaces and tabs keep an argument as one entry

- **WHEN** a Windows child that parses argv with the MSVC CRT receives an
  argument containing spaces or tabs
- **THEN** the child SHALL parse it as one argv entry with the spaces or tabs
  intact

#### Scenario: Embedded quotes are parsed as literal quotes

- **WHEN** a Windows child receives an argument containing `"` and backslash
  runs immediately before `"`
- **THEN** the child SHALL parse each quote and backslash run verbatim in one
  argv entry

#### Scenario: Trailing backslashes are preserved

- **WHEN** a Windows child receives a quoted argument ending in one or more
  backslashes
- **THEN** the child SHALL parse the argument with all trailing backslashes
  intact and no escaped closing quote

#### Scenario: Backslash runs before ordinary characters are preserved

- **WHEN** a Windows child receives a quoted argument containing a run of
  two or more backslashes followed by an ordinary character (not `"`)
- **THEN** the child SHALL parse the argument with that backslash run
  unchanged

#### Scenario: Executable path containing spaces is quoted

- **WHEN** `fun_process_spawn` is called on Windows with an executable path
  containing spaces
- **THEN** the child executable SHALL start and receive its arguments
  normally

### Requirement: Windows spawn rejects an overlong command line

On Windows, when the quoted and escaped command line plus its terminating NUL
does not fit the spawn command-line capacity of 4096 bytes,
`fun_process_spawn` SHALL fail synchronously with
`ERROR_CODE_BUFFER_TOO_SMALL` and `ASYNC_ERROR` status, SHALL NOT truncate
the command line, SHALL NOT start a child process and SHALL leave
`out->_handle` NULL. The check SHALL account for the expanded escaped length,
not only raw argument lengths.

#### Scenario: Overlong arguments fail with buffer too small

- **WHEN** `fun_process_spawn` is called with arguments whose total length
  exceeds the available command-line capacity
- **THEN** the returned `AsyncResult` SHALL have `ASYNC_ERROR` status and
  `ERROR_CODE_BUFFER_TOO_SMALL` error code
- **AND** `out->_handle` SHALL remain NULL
- **AND** no child process SHALL be started

#### Scenario: Escaping expansion causes overflow

- **WHEN** arguments fit in raw length but quoting and backslash doubling
  make the escaped command line exceed 4096 bytes including the NUL
- **THEN** `fun_process_spawn` SHALL fail with `ERROR_CODE_BUFFER_TOO_SMALL`
- **AND** SHALL NOT truncate the command line or start a child process

#### Scenario: Exact capacity boundary is accepted and one byte more fails

- **WHEN** on Windows the quoted and escaped command line including separator
  spaces and the terminating NUL occupies exactly 4096 bytes
- **THEN** `fun_process_spawn` SHALL succeed and the child SHALL start
- **AND** when the same command line requires 4097 bytes including the NUL,
  `fun_process_spawn` SHALL fail with `ERROR_CODE_BUFFER_TOO_SMALL` and start
  no child

#### Scenario: Separator spaces count toward capacity

- **WHEN** on Windows the arguments and executable token would fit in 4096
  bytes including the NUL without their separator spaces but exceed 4096
  bytes with those spaces
- **THEN** `fun_process_spawn` SHALL fail with `ERROR_CODE_BUFFER_TOO_SMALL`
  and start no child

### Requirement: Spawn failure paths release all pipe handles

On Windows, if `fun_process_spawn` fails after creating pipe handles,
including command-line construction overflow, executable-not-found, other
`CreateProcess` failures and post-spawn handle-allocation failure, it SHALL
close every handle it opened before returning (pipe handles; on post-spawn
failure also terminate the started process and close process and thread
handles), so repeated failures do not accumulate handles.

#### Scenario: Overlong command line leaks no pipe handles

- **WHEN** `fun_process_spawn` fails with `ERROR_CODE_BUFFER_TOO_SMALL`
  repeatedly on Windows
- **THEN** the process handle count SHALL NOT grow with the number of failed
  attempts
- **AND** no child process SHALL be started

#### Scenario: Executable-not-found failure closes pipe handles

- **WHEN** `fun_process_spawn` fails because the executable does not exist,
  repeatedly
- **THEN** all pipe handles opened for the attempt SHALL be closed before the
  error is returned
- **AND** the process handle count SHALL NOT grow with the number of failed
  attempts

#### Scenario: Post-spawn handle allocation failure cleans up

- **WHEN** on Windows `CreateProcessA` succeeds but allocating the process
  handle state fails
- **THEN** `fun_process_spawn` SHALL terminate the started process, close the
  process and thread handles and close the remaining pipe handles before
  returning the spawn error

### Requirement: Failed spawns leave out->_handle NULL

When `out` is non-NULL, `fun_process_spawn` SHALL set `out->_handle` to NULL
at entry before validating arguments or delegating to the platform spawn, so
every failure (NULL executable, executable not found, Windows command line
too long, pipe/spawn/handle failure) leaves `out->_handle` NULL on both
platforms; success sets it before returning.

#### Scenario: Failed spawn clears a pre-existing handle value

- **WHEN** a caller passes a `ProcessResult` whose `_handle` is non-NULL and
  `fun_process_spawn` fails (NULL executable or executable not found)
- **THEN** the returned result SHALL indicate an error
- **AND** `out->_handle` SHALL be NULL on both Windows and Linux

### Requirement: Spawn argument contract is documented in process.h

The `fun_process_spawn` documentation in
`include/fundamental/process/process.h` SHALL state that `args` is a
NULL-terminated array (`NULL` means no arguments), `args[0]` is the program
name and is not delivered as an argument (`argv[1..]` receive `args[1..]`;
child `argv[0]` is platform-defined), and each `args[i]` for `i >= 1` is
delivered as one verbatim argument on all platforms (byte-exact for
ASCII/active Windows ANSI code page; Windows non-ASCII conversion out of
scope).

#### Scenario: Header documents the argument contract

- **WHEN** a caller reads the `fun_process_spawn` comment in `process.h`
- **THEN** it SHALL state the NULL-terminated array contract and that `NULL`
  means no arguments, that `args[0]` is the program name and is not delivered
  as an argument while `argv[1..]` receive `args[1..]` and child `argv[0]` is
  platform-defined, and that each `args[i]` for `i >= 1` is delivered as one
  verbatim argument on all platforms (byte-exact for ASCII/active Windows ANSI
  code page; Windows non-ASCII conversion out of scope)

### Requirement: Spawn result states are documented in process.h

The `ProcessResult` struct comment in `include/fundamental/process/process.h`
SHALL state that `_handle` is set on successful spawn and NULL on failure;
the `fun_process_spawn` comment SHALL state that success returns
`ASYNC_PENDING` immediately with `out->_handle` set before returning, while
failures such as `ERROR_CODE_BUFFER_TOO_SMALL` return `ASYNC_ERROR`
synchronously with `out->_handle` NULL.

#### Scenario: ProcessResult comment documents handle state

- **WHEN** a caller reads the `ProcessResult` struct comment in `process.h`
- **THEN** it SHALL state that `_handle` is set on successful spawn and NULL
  on failure

#### Scenario: fun_process_spawn comment documents result states

- **WHEN** a caller reads the `fun_process_spawn` comment in `process.h`
- **THEN** it SHALL state that success returns `ASYNC_PENDING` immediately
  with `out->_handle` set before returning, and that failures (including
  `ERROR_CODE_BUFFER_TOO_SMALL`) return `ASYNC_ERROR` synchronously with
  `out->_handle` NULL
