# Spec Delta

## MODIFIED Requirements

### Requirement: GGUF file open and close

The system SHALL provide `fun_gguf_open(String path)` to memory-map a GGUF file and `fun_gguf_close(GGufFile *file)` to release resources.

#### Scenario: Open valid GGUF file

- **WHEN** `fun_gguf_open` is called with a valid GGUF v3 file path
- **THEN** it returns a non-NULL GGufFile pointer

#### Scenario: Open invalid file

- **WHEN** `fun_gguf_open` is called with a non-GGUF file
- **THEN** it returns an error

#### Scenario: Close releases mmap

- **WHEN** `fun_gguf_close` is called on an open file
- **THEN** the memory mapping and file handles are released
- **AND** on Linux the unmap request SHALL cover the full mapped length, so the
  mapping no longer appears in the process memory map after close

#### Scenario: Freestanding close needs no libc

- **WHEN** the Linux GGUF backend is linked into a `-nostdlib` binary
- **THEN** opening and closing a file SHALL work without `open`, `fstat`,
  `mmap`, `munmap` or `close` resolving from libc