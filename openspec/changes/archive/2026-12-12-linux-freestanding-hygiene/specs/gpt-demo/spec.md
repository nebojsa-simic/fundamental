# Spec Delta

## MODIFIED Requirements

### Requirement: Cross-platform demo build

The gpt-demo SHALL build on both Windows and Linux from platform-specific
build scripts that select platform-specific arch files, and SHALL contain no
operating-system-specific code in its shared source files.

#### Scenario: Windows build

- **WHEN** `build-windows-amd64.bat` is executed
- **THEN** it compiles the demo with the windows-amd64 timing arch file into
  `demo.exe`

#### Scenario: Linux build

- **WHEN** `build-linux-amd64.sh` is executed
- **THEN** it compiles the demo with the linux-amd64 timing arch file into a
  Linux executable using `gcc`
- **AND** the link uses `-nostdlib -ffreestanding` and resolves every symbol
  from the library, with no C runtime, `libgcc` or substitute linkage
- **AND** the resulting executable starts and reports its usage

#### Scenario: Portable timing

- **WHEN** the demo measures elapsed time
- **THEN** it uses the platform's monotonic clock through a demo-local timing
  abstraction, not a direct OS API call in shared code