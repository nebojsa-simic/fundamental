# Proposal

## Why

The repository-wide test runners compile all 55 test suites serially, so a full
run spends most of its wall-clock time waiting on independent, non-conflicting
gcc invocations. Parallelizing the compile phase up to the processor count will
cut that wall-clock time substantially without touching any per-suite build
flags or source lists.

## What Changes

- `run-tests-windows-amd64.bat` becomes a thin wrapper that delegates to a new
  `run-tests-windows-amd64.ps1`, which compiles every discoverable suite
  concurrently (bounded by the logical processor count) and then runs each
  test entry point serially.
- `run-tests-linux-amd64.sh` is edited in place to compile suites concurrently
  (bounded by `nproc`) and run them serially.
- The compile phase alone is parallelized; the run phase stays serial so the
  fixed loopback ports and scratch-fixture usage in the network, http, and file
  suites never collide.
- The observable contract is preserved: the `passed=<n> failed=<n>
  skipped=<n>` summary line, the skip messages, `All tests completed
  successfully`, `No test suite was run`, and the exit status semantics are all
  unchanged. The `Failed suites:` list keeps the same `  - <label>[<stage>]`
  format and is now explicitly deterministic (alphabetically by label), which
  on the dev platform produces the same bytes as the serial runner.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `test-suite-runner`: the runners now compile discovered suites concurrently
  up to the processor count and run them serially; the compile-phase outcome of
  one suite still cannot stop or hide another, and the aggregate summary, skip
  semantics, and exit status are unchanged, while the `Failed suites:` list
  gains an explicit deterministic (alphabetical by label) ordering.

## Impact

- Affected code: `run-tests-windows-amd64.bat` (thin wrapper),
  `run-tests-windows-amd64.ps1` (new), `run-tests-linux-amd64.sh` (edited in
  place).
- No per-suite build script, gcc flag, or source list changes.
- No changes to compiler selection (always gcc) or to any shared test
  scaffolding (`tests/network_peer.h`, `tests/file_fixture.h`).
- Out of scope: demos (no build-all demo runner exists), the fundamental-cli
  smoke tests, incremental compilation, and parallelizing the run phase.