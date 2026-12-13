# Tasks

## 1. Windows IoRing read fix and its tests

- [x] 1.1 In `arch/file/windows-amd64/fileReadRing.c`, zero-initialise the
  `IORING_CQE`, accept a record only when the pop returns `S_OK` (treat
  `S_FALSE` as pending with no state change and any other code as a failure),
  process it only when `cqe.UserData == state->request_id`, start
  `next_read_request_id` at `1` (skipping `0` on wrap), initialise
  `state->file_handle` and add the destroy/finish helpers. Verify
  `tests/fileRead/build-windows-amd64.bat` compiles without warnings and the
  existing suite still passes; verify by inspection of the diff that no
  `SUCCEEDED(...)` test remains on the pop result, that the `S_FALSE` branch
  returns before touching `state` or `result`, and that every other code
  releases the handle and state.
- [x] 1.2 In the same poll, report a matching successful completion whose
  `cqe.Information < bytes_to_read` as `ASYNC_ERROR` with
  `ERROR_RESULT_FILE_EOF` in that same poll (not via `state->async_status`).
- [x] 1.3 In `tests/fileRead/test.c`, add the ring test harness: each case
  reports through a helper that prints `GREEN_CHECK <name>` or `FAIL: <name>`,
  and `main()` counts failures and returns non-zero. Add a tri-state availability
  probe (available / `CreateIoRing failed` → print
  `skipped ... (IoRing unavailable)` / fixture failure → test failure), bound
  the ring awaits, and guard the direct poll against a `NULL` poll function.
  Report ring assertions through the helper instead of `assert()` (keep
  `assert()` only for fixture setup) and do not add sources to the build script.
- [x] 1.4 Add the read ring cases: exact read, a non-zero offset inside a larger
  file, a single direct poll that reports completion only with the bytes
  present, 16 bytes from a 4-byte file, offset past EOF, offset equal to the
  file size on a non-empty file, empty file, zero-byte read with an untouched
  buffer, and a missing file. Verify every case prints a green check and the
  suite exits `0`; temporarily revert the `Information` check locally to confirm
  the short-read case then fails, and restore it.

## 2. Windows IoRing write and append fix and their tests

- [x] 2.1 In `arch/file/windows-amd64/fileWriteRing.c`, apply the same
  completion acceptance (only `S_OK`, `S_FALSE` pending, other codes fail),
  request ids from `1`, destroy/finish helpers and `file_handle` initialisation;
  create the ring with `IORING_VERSION_3` (version 1/2 do not support
  `IORING_OP_WRITE`); report a matching success whose
  `Information < bytes_to_write` as `ASYNC_ERROR`/`ERROR_CODE_FILE_IO_FAILED`.
  Verify `tests/fileWrite/build-windows-amd64.bat` compiles and the existing
  suite passes.
- [x] 2.2 In the ring section of `arch/file/windows-amd64/fileAppend.c`, apply
  the same completion acceptance, request ids, helpers and
  `Information < bytes_to_append` check (`ERROR_CODE_FILE_IO_FAILED`), and
  create the ring with `IORING_VERSION_3`. Verify
  `tests/fileAppend/build-windows-amd64.bat` compiles and the existing suite
  passes.
- [x] 2.3 Add Windows ring write cases to `tests/fileWrite/test.c` (exact write,
  non-zero offset patch, missing directory, single direct poll with the bytes on
  the file) using the same helper/aggregate pattern as 1.3. Verify
  `.\build-windows-amd64.bat` then `.\test.exe` prints a green check for each and
  exits `0`.
- [x] 2.4 Add the Windows-only `tests/fileAppendRing/` suite
  (`build-windows-amd64.bat` + `test.c`) so the shared
  `tests/fileAppend/test.c` stays platform-neutral: exact append, missing
  directory, zero-byte append and a single direct poll with the bytes on the
  file, plus the tri-state probe and bounded await. Verify `.\test.exe` prints a
  green check for each and exits `0`.

## 3. Specification

- [x] 3.1 Confirm the delta in
  `openspec/changes/fix-windows-iring-read-completion/specs/file/spec.md` keeps
  the existing Linux short-read scenario verbatim, adds the Windows short-read
  and at/past-EOF scenarios, and states the read/write/append completion
  contract with the short ring write/append and failed-pop scenarios; confirm
  `openspec validate fix-windows-iring-read-completion --strict` passes.

## 4. Cross-platform regression

- [x] 4.1 Run `run-tests-windows-amd64.bat` from the repository root and record
  `passed=/failed=/skipped=` with `tests/fileRead`, `tests/fileWrite` and
  `tests/fileAppendRing` passing.
- [x] 4.2 Run `./run-tests-linux-amd64.sh` in WSL and record the summary; the
  library change touches only `arch/file/windows-amd64`, so no Linux result
  should change.

## Workflow follow-up

- Archive the change with `openspec archive fix-windows-iring-read-completion -y`
  once review, QA and security review are green.
- Re-vendor into `../fundamental-cli` and run `smoke-test-windows-amd64.bat`
  before pushing (AGENTS.md pre-push requirement).
- Close #28 as completed by this change.
