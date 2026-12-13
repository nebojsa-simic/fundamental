# Tasks

## 1. Shared helper and read strategy

- [x] 1.1 Add `arch/file/windows-amd64/ring_shared.h`: `RingRequest` (id, `IORING_CQE` slot, `has_completion`, `cancelled`, `release`/`owner`, list link) and `RingShared` (handle, pending list, id counter, `SRWLOCK`), with `static inline` registry helpers (`ring_shared_init_request`, `ring_shared_ensure` — re-testing the handle under the lock, creating only if still absent, and draining plus reaping once when the ring already exists — `ring_shared_lock`/`_unlock`, `ring_shared_allocate_id`, `ring_shared_register`, `ring_shared_unlink_locked`, `ring_shared_find_locked`, `ring_shared_unregister`, `ring_shared_drain_locked`, `ring_shared_reap_cancelled_locked`, `ring_shared_poll`, `ring_shared_cancel` (mark + drain + reap) and `ring_shared_cancel_result` (detach the result, then cancel)). The header is included after each strategy's `WINAPI_FAMILY`/`NTDDI_VERSION` block, next to `ioringcompat.h`/`<ioringapi.h>`. Verify by compiling a throwaway probe translation unit under `%TEMP%` (same defines, then the header) with `gcc -std=c17 -fsyntax-only -I include`, and by running `code-format.bat` and confirming it leaves the new file unchanged.

- [x] 1.2 Rewire `arch/file/windows-amd64/fileReadRing.c` onto `RingShared`: drop `RingReadState.request_id`/`async_status`, build + submit + register under the lock, poll through `ring_shared_poll`, keep the `Information` and `ResultCode` checks in the strategy, and on `ERROR_CODE_ASYNC_TIMEOUT` at poll entry clear `result->state`/`result->poll`, mark the request cancelled and drain once through `ring_shared_cancel` (which releases it immediately when its record already landed). Verify `tests/fileRead/build-windows-amd64.bat` builds and every existing read test (including the at/past-EOF ring cases) still passes.

- [x] 1.3 Add the routing cases to `tests/fileRead/test.c`: (a) a ring read starting at EOF whose record stays unpolled, then an ordinary ring read — drive both to terminal and assert the EOF read is `ASYNC_ERROR`/`ERROR_CODE_FILE_EOF` with its buffer left untouched, and the ordinary read is `ASYNC_COMPLETED` with its file's bytes (this covers "Foreign completion is not applied to the polling request": the ordinary read's result is not the EOF record's error); (b) the same EOF/ordinary pair with `FileAdaptiveState{ .iops_ema = 1000.0f, .last_op_ns = 1 }` and `FILE_MODE_AUTO`, asserting the same pairing. Do not assert `ASYNC_PENDING` for the ordinary read: on this host its own record is already queued, so a single drain completes it. Verify the suite passes and that case (a) fails against the pre-change poll (recorded as the negative control in `design.md`).

- [x] 1.4 Add the cancel and submit-failure cases to `tests/fileRead/test.c`: (a) a named-pipe ring read is genuinely pending, so `fun_async_await(&result, 50)` times out, the result no longer exposes `state`/`poll`, and a later ring read is correct after the pipe is written; (b) `SubmitIoRing` is interposed in the test binary (forwarding to the real kernel32 export) to fail once, both after the entry was submitted and before it was submitted - the call must return `ASYNC_ERROR` with `SubmitIoRing failed`, a later ring read must be correct, and the failed request file must be deletable once that read has drained the ring; (c) keep the opportunistic await(0) case for a cached file read. Update the stale "the poll ignores the cancellation marker" comment in the existing `ring_read` helper. Verify the suite passes repeatedly (no flake).

- [x] 1.5 Cover the parts the public API cannot reach directly, with the library unchanged: a white-box case for the registry reap contract (cancelled request with its completion already in its slot, plus a live slot-filled request that must survive); a two-thread case that creates and polls ring reads on one strategy context; and a fault-injection case that interposes `PopIoRingCompletion` to hide one pop, so an ordinary read drains a pending pipe read record into its slot before that read is cancelled, with `GetProcessHandleCount` asserting both handles were released. Verify the suite passes and that both reap cases fail when the reap pass is removed (checked locally).

## 2. Write strategy

- [x] 2.1 Rewire `arch/file/windows-amd64/fileWriteRing.c` the same way as 1.2 (shared context, locked build/submit/register, routed poll, cancel mark that must not touch `state` afterwards, `Information` check kept) and verify `tests/fileWrite/build-windows-amd64.bat` builds with every existing write test passing.

- [x] 2.2 Add an overlapping-writes case to `tests/fileWrite/test.c`: four distinct files written with distinct patterns by four ring writes started before any poll, polled out of order — each result completes and each file holds only its own content. Verify the suite passes.

## 3. Append strategy

- [x] 3.1 Rewire the ring section of `arch/file/windows-amd64/fileAppend.c` the same way as 1.2 and verify `tests/fileAppendRing/build-windows-amd64.bat` builds with every existing append test passing.

- [x] 3.2 Add an overlapping-appends case to `tests/fileAppendRing/test.c`: four distinct files appended by four ring appends started before any poll, polled out of order — each result completes and each file holds only its own appended content. Verify the suite passes.

## 4. Integration

- [x] 4.1 Run `run-tests-windows-amd64.bat` and confirm `failed=0` with no suite skipped that has a Windows build script; run `run-tests-linux-amd64.sh` in WSL and confirm it is unchanged and green (the change touches Windows-only units).

- [x] 4.2 Run `code-format.bat`, confirm `git diff --stat` shows no formatting-only change to unrelated files, then run `openspec validate windows-iring-completion-routing --strict` and confirm the change is valid.

- [x] 4.3 In every `demos/*` that has a `build-windows-amd64.bat`, run `..\validate-demo.bat` and the build script; confirm every demo builds and remove the generated binaries. Note demos that need an external fixture or network as skipped with the reason.

- [x] 4.4 Vendor the library into `../fundamental-cli`: run the tracked `./vendor-fundamental.sh` from Git Bash (the batch vendor script no longer exists in that repository), confirm `vendor/fundamental/arch/file/windows-amd64/ring_shared.h` exists and the three ring sources carry the routed poll, then run `smoke-test-windows-amd64.bat` and confirm it passes.

## Workflow follow-up

- Archive the change with `openspec archive windows-iring-completion-routing -y` once review, QA and the security review are green.
- Commit and push the repository and the re-vendored `fundamental-cli`, then close issue #26 with the commit reference.
