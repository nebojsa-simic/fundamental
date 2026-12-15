# Spec Delta

## ADDED Requirements

### Requirement: Runner invokes each suite in its own directory

The runner SHALL invoke a suite's build script and its test entry point with the
suite directory as the working directory, so a suite can address its fixtures by
a bare relative path and does not depend on where the runner was started.

#### Scenario: Build and run share the suite directory

- **WHEN** the runner builds and then executes a suite
- **THEN** both the build script and the test entry point SHALL run with the
  suite directory as the working directory

#### Scenario: Relative fixture path resolves inside the suite

- **WHEN** a suite creates a fixture from the shared test source under a bare
  relative name while the runner executes it
- **THEN** the fixture SHALL be created inside that suite's directory
- **AND** it SHALL NOT be created in the repository root