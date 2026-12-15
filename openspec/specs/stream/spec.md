# Stream Module Specification

## Purpose
The stream module provides a pull-based, provider-driven byte-stream abstraction for reading byte sequences from a file (via a caller-owned `FileHandle`) or from a caller-owned memory buffer.

## Requirements

### Requirement: Stream Type and VTable

The stream module SHALL define a `FunStreamVTable` with `read` and `close` function pointers, a `FunStream` struct pairing a vtable pointer with opaque state, and provider state structs `FunFileStreamState` and `FunMemoryStreamState`. All types SHALL be caller-allocated and visible in the public header.

#### Scenario: Stream struct layout

- **WHEN** `FunStream` is inspected
- **THEN** it SHALL contain a `const FunStreamVTable *vtable` and a `void *state`
- **AND** `FunStreamVTable` SHALL contain `AsyncStatus (*read)(void *, void *, size_t, size_t *, ErrorResult *)` and `AsyncStatus (*close)(void *)`

#### Scenario: Provider state structs are caller-owned

- **WHEN** `FunFileStreamState` is inspected
- **THEN** it SHALL contain a `FileHandle *handle` and a `uint64_t offset`
- **WHEN** `FunMemoryStreamState` is inspected
- **THEN** it SHALL contain a `const void *data`, a `size_t length` and a `size_t offset`

### Requirement: File Stream Construction

`fun_stream_from_file(FunFileStreamState *state, FileHandle *h, FunStream *out)` SHALL return an `AsyncResult` and SHALL initialize the state with the given handle, reset the offset to zero, and populate `out` with the file vtable. The file handle SHALL remain caller-owned; the stream SHALL NOT close it.

#### Scenario: Construct a file stream from an open handle

- **WHEN** `fun_stream_from_file` is called with a valid state and an open read-capable handle
- **THEN** the result SHALL be `ASYNC_COMPLETED` with no error
- **AND** `state->offset` SHALL be `0`
- **AND** `out->vtable` SHALL point to the file provider vtable

#### Scenario: Null parameters

- **WHEN** `fun_stream_from_file` is called with a NULL state, handle or out pointer
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_NULL_POINTER`

#### Scenario: Closed handle

- **WHEN** `fun_stream_from_file` is called with a handle that is not open
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_OPEN`

### Requirement: Resume a file stream at an offset

After `fun_stream_from_file` resets `state->offset` to zero, the caller MAY set a non-zero offset before the first `fun_stream_read` to resume from that position. The stream SHALL read from the offset stored in `state->offset` at the time `read` is called.

#### Scenario: Resume from a non-zero offset

- **WHEN** `state->offset` is set to `N` before the first `fun_stream_read`
- **THEN** the first read SHALL deliver bytes starting at file offset `N`

### Requirement: Memory Stream Construction

`fun_stream_from_memory(FunMemoryStreamState *state, const void *data, size_t length, FunStream *out)` SHALL return an `AsyncResult` and SHALL initialize the state with the buffer, reset the offset to zero, and populate `out` with the memory vtable.

#### Scenario: Construct a memory stream

- **WHEN** `fun_stream_from_memory` is called with valid state, data and length
- **THEN** the result SHALL be `ASYNC_COMPLETED` with no error
- **AND** `state->offset` SHALL be `0`
- **AND** `out->vtable` SHALL point to the memory provider vtable

#### Scenario: Empty memory buffer

- **WHEN** `fun_stream_from_memory` is called with `length == 0`
- **THEN** the result SHALL be `ASYNC_COMPLETED` with no error
- **AND** the first `fun_stream_read` SHALL complete with `got == 0`

#### Scenario: Null data with zero length

- **WHEN** `fun_stream_from_memory` is called with `data == NULL` and `length == 0`
- **THEN** the result SHALL be `ASYNC_COMPLETED` with no error

#### Scenario: Null data with non-zero length

- **WHEN** `fun_stream_from_memory` is called with `data == NULL` and `length > 0`
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_NULL_POINTER`

### Requirement: Stream Read Operation

`fun_stream_read(FunStream *stream, void *dest, size_t capacity, size_t *got)` SHALL return an `AsyncResult` and SHALL dispatch to the vtable's `read` function. `*got` SHALL be set on terminal completion and left untouched on error.

#### Scenario: Read through a file stream

- **WHEN** `fun_stream_read` is called on a file stream backed by a handle with data available
- **THEN** the file provider's `read` SHALL call `fun_file_read_at` from the stored offset
- **AND** `state->offset` SHALL advance by `*got` on success

#### Scenario: Read through a memory stream

- **WHEN** `fun_stream_read` is called on a memory stream with data remaining
- **THEN** the memory provider's `read` SHALL use `fun_memory_copy` to copy up to `capacity` bytes
- **AND** `state->offset` SHALL advance by `*got`

#### Scenario: Null vtable stream

- **WHEN** `fun_stream_read` is called on a `FunStream` whose `vtable` field is NULL
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_OPEN`

#### Scenario: Provider error propagates

- **WHEN** `fun_stream_read` is called and the provider's `read` function returns `ASYNC_ERROR`
- **THEN** `fun_stream_read` SHALL return `ASYNC_ERROR` with the error the provider set in `*error`

#### Scenario: got is zero at EOF

- **WHEN** `fun_stream_read` is called at or past the end of the data
- **THEN** the result SHALL complete without error with `*got == 0`

#### Scenario: Short read is not an error

- **WHEN** fewer than `capacity` bytes remain but more than zero
- **THEN** the result SHALL complete without error with `*got` less than `capacity`

#### Scenario: Zero capacity

- **WHEN** `fun_stream_read` is called with a valid non-NULL stream and `capacity == 0`
- **THEN** the result SHALL complete without error with `*got == 0`
- **AND** the underlying resource SHALL NOT be accessed

#### Scenario: Null stream

- **WHEN** `fun_stream_read` is called with a NULL stream
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_NULL_POINTER`

#### Scenario: Null destination with non-zero capacity

- **WHEN** `fun_stream_read` is called with `dest == NULL` and `capacity > 0`
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_NULL_POINTER`

### Requirement: File Stream is Non-Owning

The file stream provider SHALL NOT close or destroy the `FileHandle` it wraps.

#### Scenario: Stream destroyed, handle lives on

- **WHEN** a file stream goes out of scope or its state is discarded
- **THEN** the caller MAY still use the `FileHandle` directly

### Requirement: Two File Streams over One Handle Do Not Interfere

Two independent `FunStream` instances constructed from the same `FileHandle` with different offsets SHALL deliver correct data for each stream without corrupting each other's position.

#### Scenario: Concurrent streams at different offsets

- **WHEN** two file streams share one handle with offsets `A` and `B`
- **THEN** reading from the first SHALL deliver bytes from offset `A`
- **AND** reading from the second SHALL deliver bytes from offset `B`

### Requirement: Memory Stream is Synchronous

The memory stream provider's `read` vtable function SHALL complete synchronously. Its `AsyncResult` SHALL be terminal (`ASYNC_COMPLETED` or `ASYNC_ERROR`) when returned; awaiting SHALL be a no-op.

#### Scenario: Memory stream read completes immediately

- **WHEN** `fun_stream_read` is called on a memory stream
- **THEN** the returned `AsyncResult` SHALL be terminal
- **AND** `fun_async_await` with any timeout SHALL return immediately with the same error

### Requirement: Buffer Ownership

The stream module SHALL only read into caller-owned buffers passed as the `dest` parameter. It SHALL NOT allocate, reallocate or take ownership of memory.

#### Scenario: Read into caller buffer

- **WHEN** `fun_stream_read` is called with a caller-allocated buffer
- **THEN** data SHALL be copied into that buffer
- **AND** the caller SHALL remain responsible for freeing the buffer

### Requirement: No Size Hint

The stream interface SHALL NOT expose a size hint or remaining-byte count. Callers determine EOF by `*got == 0` on a completed read.

#### Scenario: Detect EOF via got of zero

- **WHEN** a caller reads in a loop
- **THEN** it SHALL detect end-of-stream when `got == 0` on a terminal result

## Constraints

- Stream types SHALL be caller-allocated; the module SHALL NOT allocate, reallocate or take ownership of caller memory.
- The file stream provider SHALL NOT close or destroy the `FileHandle` it wraps; the handle lifecycle stays with the caller.
- The file and memory providers SHALL return a terminal status from their vtable `read` function.