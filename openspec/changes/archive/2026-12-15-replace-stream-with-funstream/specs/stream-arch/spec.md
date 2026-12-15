# Spec Delta: Stream Arch

## REMOVED Requirements

### Requirement: Arch layer provides stream handle close

**Reason**: The arch/stream/ layer is retired. File I/O goes through `fun_file_read_at` (whose handle lifecycle is already in the `file` spec), and memory streaming uses `fun_memory_copy` with no platform-specific code. No arch-layer translation unit remains for the stream module.

**Migration**: Callers that previously relied on `fun_stream_close` to release the file handle should use `fun_file_close` directly. Callers that opened a file through the old stream API should open it with `fun_file_open` and pass the handle to `fun_stream_from_file`.