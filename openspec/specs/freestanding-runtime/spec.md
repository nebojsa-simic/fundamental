# freestanding-runtime Specification

## Purpose

Runtime support needed to link and run `-nostdlib` freestanding binaries without
`libgcc` or a C standard library, including the Windows stack-probe helper.

## Requirements

### Requirement: Freestanding Windows stack-probe support

A Windows x86-64 freestanding build that links the library's startup object
SHALL resolve the compiler-generated `___chkstk_ms` stack-probe helper from the
library, so stack probing can stay enabled without linking `libgcc`.

#### Scenario: Large frame links without libgcc
- **WHEN** a Windows x86-64 freestanding binary is linked with `-nostdlib`,
  without `-mno-stack-arg-probe`, and with the library's Windows startup object,
  and a translation unit contains a function whose frame triggers the
  compiler's stack-probe call
- **THEN** the link SHALL succeed without `libgcc`

#### Scenario: Large frame executes safely
- **WHEN** a function whose frame triggers stack probing is called in a
  freestanding Windows binary
- **THEN** the function SHALL complete without an access violation
- **AND** every page of its frame SHALL be readable and writable

### Requirement: Stack-probe helper ABI

`___chkstk_ms` SHALL preserve the caller's requested frame size in `RAX` and
SHALL leave `RCX` and `RBX` unchanged.

#### Scenario: Requested size survives the probe
- **WHEN** the helper is called with any requested size in `RAX` and returns
- **THEN** `RAX` SHALL still contain the requested size

#### Scenario: Registers survive the probe
- **WHEN** the helper is called with sentinel values in `RCX` and `RBX` and
  returns
- **THEN** `RCX` and `RBX` SHALL still contain those sentinels

#### Scenario: Frame within one page
- **WHEN** the requested size is at most one 4 KiB page
- **THEN** the helper SHALL perform a single probe at the requested depth
  (`return-address slot + 8 - size`) and SHALL NOT probe a full page below it
- **AND** it SHALL return with `RAX` unchanged
