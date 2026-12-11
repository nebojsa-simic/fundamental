# Tasks

## 1. Hermetic fixtures

- [x] 1.1 Add `setup_fixtures()` to `tests/file_exists/test_file_exists.c`:
  create `test_output_file_exists/` (unique to this suite so it cannot collide
  with `tests/filesystem`, which also uses `test_output/`) and its
  `existing_dir/`, `dir_exists_test/`, `path_exists_dir/` subdirectories with
  `fun_filesystem_create_directory`, then create
  `file_exists_test.txt`, `existing_file.txt`, `path_exists_file.txt` with
  `fopen(path, "wb")`
- [x] 1.2 Add `cleanup_fixtures()`: `remove()` the three files, then remove the
  three fixture directories and the fixture root with
  `fun_filesystem_remove_directory`
- [x] 1.3 Call setup before the first test group and cleanup after the last in
  `main`; print a distinct final line when any assertion failed

## 2. Failures must fail the run

- [x] 2.1 Increment a `g_failures` counter in `print_test_result` on failure and
  return `g_failures ? 1 : 0` from `main`

## 3. Linux build

- [x] 3.1 Add `src/console/console.c` and
  `arch/console/linux-amd64/console.c` to `tests/file_exists/build-linux-amd64.sh`
  (the test calls `fun_console_*` but the script never linked the console
  module, so the Linux suite could not build)

## 4. Verification

- [x] 4.1 Delete `tests/file_exists/test_output/`, then build and run the suite
  on Windows: all 12 assertions pass and the fixture directory is gone
  afterwards
- [x] 4.2 Delete `test_output/`, then build and run on Linux via WSL: all 12
  assertions pass (exit 0) and the fixture directory is gone afterwards
- [x] 4.3 Confirm the suite still passes when `test_output/` and all known
  fixtures already exist (idempotent setup, exit 0, cleaned up), and that a
  blocked fixture path (a file named `test_output`) makes setup fail and the
  process exit 1
- [x] 4.4 Confirm `git status` shows no new untracked fixture files (the
  directory stays ignored and is cleaned up); both platforms also build clean
  with `-Wall -Wextra -Werror`; removing the now-unused OS includes also drops
  the file's platform `#ifdef` from shared test code