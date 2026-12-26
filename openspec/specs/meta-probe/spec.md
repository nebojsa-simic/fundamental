# meta-probe Specification

## Purpose

The `meta-probe` diagnostic demo prints the metadata key-value table of a GGUF model file so a developer can inspect tokenizer and other header fields without a debugger.

## Requirements

### Requirement: Probe uses validated opens

`demos/meta-probe` SHALL accept an optional file path argument and default to
the GPT-OSS fixture. It SHALL open the file through `fun_gguf_open` and SHALL
reject a file that the parser rejects with an error message and a non-zero exit.

#### Scenario: Rejected file fails cleanly

- **WHEN** the probe is pointed at a truncated or otherwise malformed GGUF file that `fun_gguf_open` rejects
- **THEN** it prints an error and exits non-zero
- **AND** it does not dereference any pointer outside the mapping

#### Scenario: Optional path override selects the file

- **WHEN** the probe is run with a model path argument
- **THEN** it opens and probes that file instead of the default fixture

### Requirement: Header field copies are bounded

Every metadata key copy and string-value copy in `demos/meta-probe` SHALL write
at most the buffer capacity minus one bytes and NUL-terminate, so an oversized
key or value is truncated instead of overflowing the stack. Every kv table
advance SHALL be checked against the mapping end by the cursor so the probe
never reads past it (a defensive property; unreachable for a file
`fun_gguf_open` accepts, which already bounds the whole table).

#### Scenario: Oversized metadata key does not fault

- **WHEN** the probe is pointed at an accepted file whose metadata key is 256 bytes or longer
- **THEN** it prints a bounded key, continues, and exits 0

#### Scenario: Oversized string value does not fault

- **WHEN** the probe is pointed at an accepted file whose string value is 256 bytes or longer
- **THEN** it prints a bounded value, continues, and exits 0

#### Scenario: Valid fixture prints its entries

- **WHEN** the probe runs against the GPT-OSS fixture
- **THEN** it prints each metadata key and value with the same field format as before the change, for printable-ASCII keys and values
