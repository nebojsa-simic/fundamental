# Proposal

## Why

`tests/file_exists` fails on a fresh checkout. Its assertions expect fixture
paths under `test_output/` (`file_exists_test.txt`, `existing_file.txt`,
`path_exists_file.txt`, `existing_dir/`, `dir_exists_test/`,
`path_exists_dir/`) but the test never creates them. The `.gitignore` rule
`tests/*/test_*` ignores the whole `test_output/` directory, and empty
directories cannot be committed anyway, so these fixtures can never exist in a
clean clone. The test also returns exit code 0 regardless of results, hiding the
failure, and its Linux build script omits the console sources so the suite does
not link on Linux.

## What Changes

- Make `tests/file_exists/test_file_exists.c` create its own fixture files and
  directories before the assertions and remove them afterwards, so the suite is
  hermetic on a fresh checkout and repeatable on both platforms.
- Track assertion failures in the test and return a nonzero exit code when any
  assertion fails.
- Add the missing console sources to `tests/file_exists/build-linux-amd64.sh`
  so the suite builds and links on Linux.

## Capabilities

### New Capabilities

(none)

### Modified Capabilities

(none)

## Impact

- `tests/file_exists/test_file_exists.c`
- `tests/file_exists/build-linux-amd64.sh`
- No library code changes; only test infrastructure.