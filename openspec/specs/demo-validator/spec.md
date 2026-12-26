# demo-validator Specification

## Purpose

The `demo-validator` checks a demo directory against the repository's demo conventions before build, selecting the correct entry-point source so a `main.c` demo is validated with the same wrong-pattern and header checks as a `demo.c` demo.

## Requirements

### Requirement: Validator detects the demo entry point

The demo validator SHALL select the demo entry-point source as `demo.c` if it
exists, otherwise `main.c` if it exists, otherwise report an error that no
entry point was found. The wrong-pattern checks and the header-reference check
SHALL run against the selected entry-point file.

#### Scenario: A main.c demo validates cleanly

- **WHEN** the validator runs in a demo directory whose entry point is `main.c`
- **THEN** it runs the wrong-pattern and header checks against `main.c`
- **AND** it reports no errors and exits zero

#### Scenario: A demo.c demo still validates cleanly

- **WHEN** the validator runs in a demo directory whose entry point is `demo.c`
- **THEN** it runs the wrong-pattern and header checks against `demo.c`
- **AND** it reports no errors and exits zero

#### Scenario: No entry point is reported as an error

- **WHEN** the validator runs in a directory that contains neither `demo.c` nor `main.c`
- **THEN** it reports an error that no entry point was found
- **AND** it exits non-zero
