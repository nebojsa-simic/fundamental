# gguf-probe Specification

## Purpose

The `gguf-probe` diagnostic demo reports the layout of a GGUF model file so a developer can inspect tensor metadata and sample weights without a debugger.

## Requirements

### Requirement: Probe uses validated opens

`demos/gguf-probe` SHALL accept an optional file path argument and default to the GPT-OSS fixture. It SHALL open the file through `fun_gguf_open` and SHALL reject a file that the parser rejects with an error message and a non-zero exit.

#### Scenario: Rejected file fails cleanly

- **WHEN** the probe is pointed at a truncated or otherwise malformed GGUF file that `fun_gguf_open` rejects
- **THEN** it prints an error and exits non-zero
- **AND** it does not dereference any pointer outside the mapping

### Requirement: Probe reads are bounds checked

Every read of the kv or tensor table, every tensor name print, every zero scan
and every sampled weight in `gguf-probe` SHALL be bounds checked against the
mapped length before it is dereferenced, so a file that `fun_gguf_open` accepts
can never make the probe read outside the mapping.

#### Scenario: Valid fixture prints its layout

- **WHEN** the probe runs against the GPT-OSS-20B fixture
- **THEN** it prints the header, kv and tensor-table offsets, the `blk.0.*` tensor types, the token-embedding and output tensor fields, and the sampled Q8_0 values

#### Scenario: Accepted file with an out-of-range tensor offset

- **WHEN** the probe is pointed at a structurally valid file that `fun_gguf_open` accepts but whose embedding or output tensor offset falls outside the data section
- **THEN** it prints the tensor fields it can derive and skips the sample reads that would fall outside the mapping
- **AND** it exits without faulting

#### Scenario: Accepted file with the kv table at end of file

- **WHEN** the probe is pointed at an accepted file whose kv table ends at the last mapped byte
- **THEN** the zero scan stops at the mapping end without dereferencing it
