# Design

## Context

Three Windows ring strategies each keep one static ring context with a `HIORING`
and a request-id counter, store the id in `IORING_CQE.UserData`, and compare the
popped record's `UserData` with their own id. The mismatch path is the defect
(see `proposal.md` — Why). Each request state holds the caller's buffer pointer,
the file `HANDLE` and the parameters.

`fun_async_await()` cancels a still-pending operation at its deadline by
pre-marking `ERROR_CODE_ASYNC_TIMEOUT` and calling the poll function one final
time; the ring polls ignore that marker today. The Linux ring strategy is not
affected (one ring per request), and `arch/file/windows-amd64` already keeps
header-only helpers (`fileAdaptive.h`, `file_error.h`).

## Goals / Non-Goals

**Goals:**

- One completion record reaches exactly one request, and that request is the one
  that submitted the operation.
- Registration and completion popping are ordered: a record can never be popped
  before its request is registered.
- No registry entry can outlive the request state it points at, and no handle is
  closed while its transfer may still be in flight (except on the
  completion-queue-failure path, see Decisions).

**Non-Goals:**

- Changing the ring strategies' availability, versions or lifetimes.
- Thread-safety work for the mmap/standard strategies.
- Redesigning `AsyncResult`, `Read`/`Write`/`Append`, `FileMode` or the adaptive
  state.
- Cancelling in-flight transfers with `BuildIoRingCancelRequest` (see Decisions).

## Decisions

### Route by `UserData` through a per-context registry

Each strategy context owns a head pointer to an intrusive singly-linked list of
registered requests. `RingRequest` carries the id, an `IORING_CQE` slot, a
`has_completion` flag, a `cancelled` flag, a `release` callback with its `owner`,
and the list link. Polling drains the queue while `PopIoRingCompletion()` returns
`S_OK` and stores each record in its owner's slot; a caller's poll returns
`ASYNC_PENDING` while its slot is empty and consumes the slot otherwise.

- Alternatives considered: a hash map (allocation and a `hashmap` dependency in
  the arch layer for a list that is a few entries long); one ring per request
  (removes the defect but pays `CreateIoRing()` per operation, defeating a
  strategy chosen when IOPS is high); serialising the strategy with an explicit
  error for concurrent use (turns a wrong result into a hard failure for callers
  that legitimately overlap operations).

### One lock per context, held across build → submit → register

`SRWLOCK` (zero-initialised, so the static contexts need no init or teardown) is
acquired exclusively at these sites:

1. `ring_shared_ensure`: it re-tests the handle **under the lock** and creates
   the ring only if it is still absent, so two concurrent first operations
   cannot both create a ring (the loser would leak its ring and its request's
   completion would never be reachable). When the ring already exists it also
   drains it once, so a request completed since its last poll (or cancelled at
   its deadline) is reclaimed even when that ring is never polled again.
2. the caller's build + submit + register sequence, held as one step.
3. `ring_shared_poll`'s queue drain.
4. `ring_shared_unregister`, used by the normal finish path and by the
   pop-failure finish path.
5. `ring_shared_cancel`, the timeout mark, which also runs one drain.

Holding the lock across build, submit and register makes the three steps atomic
with respect to any drain: a record can only exist after the submit, and the
request is already registered when the lock is released. Registering before
submitting would need an unregister on a failed submit; submitting first would
let a concurrent drain pop the record as unowned before the register.

Because `ring_shared_unregister()` and `ring_shared_cancel()` take the lock
themselves, the drain's `release` callback runs *with the lock held* and must not
re-enter the ring (SRWLOCK is not recursive). `release` only closes the handle
and frees the memory; the reap pass saves each entry's `next` link before it
unlinks and releases, or the loop would read a freed node.

- Alternatives considered: `CRITICAL_SECTION` (needs explicit init plus a
  teardown path that does not exist) and no lock at all (concurrent polls race
  on the completion queue, which is what this change fixes).

### Defer releasing a cancelled request until its record is drained

The timeout path first clears `result->state` and `result->poll`, then, under the
lock, marks the request `cancelled`, drains once and reaps every cancelled entry
that already holds a completion — whether this drain popped it or an earlier
drain (an earlier poll of another request, or a previous cancellation) stored it
in the slot. Reaping such an entry matters because no further record will ever
carry its id: without it the state and handle would leak for the process
lifetime. A request whose transfer is still in flight stays registered with
`cancelled` set; the next drain that observes its record unlinks it and calls
`release` (close handle, free state). The strategy then returns `ASYNC_ERROR`,
and `fun_async_await()` re-asserts the timeout status. Consequences:

- the registry never holds a pointer to freed state, because a request is only
  unlinked and freed after its own record was observed (the transfer is over) or
  after a normal/pop-error finish;
- no handle is closed while its transfer may still be in flight, except on the
  pop-failure path below;
- a record that arrived just before the mark is not stranded, and neither is one
  that a concurrent drain had already stored in the slot;
- `ring_shared_cancel` can release the cancelling request itself, so the calling
  strategy must not dereference its `state` after the call: no status decision,
  no adaptive update, no second use of `state->shared`;
- a cancelled request whose transfer never completes keeps its state, handle and
  registry entry until the process ends, exactly like today's leak; a transfer
  that does complete is released at the next drain of that ring (a poll, another
  cancellation, or the next ring creation, which drains in
  `ring_shared_ensure`).

`BuildIoRingCancelRequest()` exists in the SDK in use and was considered for
stopping the transfer promptly. It is rejected: cancellation is itself
asynchronous, so it does not remove the window in which the transfer can still
write into the caller's buffer; it adds a second queued request, a second id and
a second record to route, and the abort still has to be observed before the
handle can be closed. Blocking the timeout path until the abort completes would
put an unbounded wait inside a cancellation.

### Discard records without a registered owner

A popped `UserData` that matches no registered request is dropped and the drain
continues. That covers a record for a request that was already reaped and a
second record for an occupied slot (one submission produces one record, so a
second cannot belong to a live transfer).

### Keep the byte-count and pop-error checks in the strategies

The helper only routes. Each strategy keeps its own `cqe.Information <
requested` check (read → `ERROR_CODE_FILE_EOF`, write/append →
`ERROR_CODE_FILE_IO_FAILED`) and its own error mapping for a completion whose
`ResultCode` failed. The only error the helper constructs is the non-`S_OK`,
non-`S_FALSE` pop failure, using byte-for-byte the mapping the strategies had.
Both finish paths (normal and pop failure) unregister before freeing.

A pop failure is the one place where a handle is closed without waiting for the
transfer: the completion queue is unreadable, so a deferred release could never
observe a record. The request is failed and released, and the failure is
reported to the caller.

### Keep a request registered when the submit fails

`SubmitIoRing` flushes the whole submission queue, so a built entry survives a
failed submit and a later submit can flush it. The strategies therefore do not
free the state or close the handle on submit failure: they register the request
as cancelled, drain once (a record that already landed is released immediately),
and return the error. Freeing immediately would let the flushed entry write
through a closed handle into a buffer the caller has already released.

The cost is explicit: if the entry is never flushed, that state, its file handle
and its registry entry stay until the process ends. This is a *new* residual
leak compared with the old code (which freed them), accepted because the
alternative is a use-after-free on the caller's buffer; the trigger is a
`SubmitIoRing` failure after a successful build, which the API documents only as
ring-level failures.

### Header-only helper (`ring_shared.h`)

Every build script lists its sources explicitly, so a new `.c` unit would mean
editing every test and demo script. The routing code therefore lives in
`arch/file/windows-amd64/ring_shared.h` as `static inline` functions, matching
`fileAdaptive.h` and `file_error.h`. Read keeps `IORING_VERSION_1`; write and
append keep `IORING_VERSION_3` because `IORING_OP_WRITE` needs it.

### Spike findings

- IoRing works on the development host, and `SRWLOCK` compiles and runs with
  MinGW-w64 16.2, so the helper and the tests are viable on the target.
- `PopIoRingCompletion()` returned queued records in submission/completion order
  in a single two-record observation (polling the first-submitted request first
  returned its own record). Routing does not depend on this: ownership comes from
  `UserData`, not from order.
- Cached and unbuffered file reads complete during `SubmitIoRing()` on this host:
  a 64 MiB and a 512 MiB `FILE_FLAG_NO_BUFFERING` read both had their record
  available at the first pop after submit. A genuinely pending file read cannot
  be produced here, so a test cannot prove that closing a handle mid-transfer is
  safe — which is why the release is deferred rather than performed in the
  cancellation poll. The Microsoft documentation for
  `BuildIoRingReadFile`/`IoRingHandleRefFromHandle` states no handle-lifetime
  rule either way.
- A naive "two overlapping small reads, poll them in reverse order" test **passes
  against the defective code**: the transfers fill their buffers before the first
  poll, so a wrong status leaves no observable trace. The same is true of the
  planned overlapping-write/append cases — they assert correct behaviour but are
  not defect evidence.
- The timing-free discriminator, verified against the defective code: leave one
  ring read's record queued unpolled (a read starting at the file size, which the
  strategy must report as `ERROR_CODE_FILE_EOF`) and start an ordinary ring read,
  polling the ordinary one first. The defective code reports the EOF read as
  `ASYNC_COMPLETED` and the ordinary read as `ASYNC_ERROR` /
  `ERROR_CODE_FILE_EOF`; correct routing reports the opposite pairing. Both
  requests terminate either way, so the assertion needs no transfer-completion
  window (it does rely on the EOF record being queued before the ordinary
  request is created).
- `BuildIoRingCancelRequest` is declared in the ioringapi.h shipped with the SDK
  used by the build (MinGW-w64 16.2).

## Risks / Trade-offs

- [A lock now sits on the ring fast path] → One exclusive lock per strategy
  context, a single drain pass per poll, and no lock in the mmap/standard
  strategies. Contention is limited to concurrent ring operations, which
  previously produced wrong results.
- [The registry holds raw pointers] → Register only after a submit was issued
  (including one that failed after a successful build); unlink and release only
  in the normal or pop-error finish path (after unregister) or in the drain or
  reap pass, after the owner's own record was observed.
- [A cancelled transfer keeps writing into the caller's buffer] → Unchanged from
  today's behaviour; the existing tests already refuse to free a buffer whose
  ring operation timed out. The cancellation test keeps its buffer alive and the
  design states the obligation instead of claiming a documented contract.
- [A deferred cancellation keeps the write handle exclusively open] → A
  cancelled ring write holds `GENERIC_WRITE` with no sharing until the next drain
  of that ring, so a later open of that path can fail with a sharing violation
  mapped to `ERROR_CODE_FILE_IO_FAILED`. If the transfer never completes the
  handle stays open until the process ends, which is today's behaviour.
- [The cancelled state is released only when a drain observes its
  completion] → `async-await` gains the deferral allowance; the release happens
  exactly once, at the cancellation poll, the next poll, or the next ring
  creation of that kind. A transfer that never completes retains the state,
  handle and buffer until the process ends, which `file.h` states.
- [A short ring write/append and a failing completion pop cannot be triggered
  through the public API] → Pre-existing coverage gap (those checks predate this
  change and are preserved unchanged); forcing them needs fault injection or a
  size-limited volume, which is out of scope.
- [A failed ring submit may leave a built entry that a later submit flushes] →
  The request stays registered as cancelled (and is drained immediately, which
  releases it when the entry already completed), so no handle is closed under the
  transfer; an entry that is never flushed keeps its state, handle and registry
  entry until the process ends. The caller's buffer can still be touched by that
  flush, which `file.h` documents.
- [The cancellation and reap paths are not reachable deterministically on this
  host] → A named-pipe read is genuinely pending, so the cancellation path is
  covered by a public-API test (await times out, the result stops exposing the
  state, a later read is correct). The submit-failure path is covered by
  interposing `SubmitIoRing` in the test binary (a Win32-level fault, library
  unchanged) for both "submitted then failed" and "never submitted". The
  slot-filled cancellation is reached by interposing `PopIoRingCompletion` to
  hide one pop, so the ordinary read's poll drains the pipe read's record into
  its slot before that read is cancelled; the released handles are asserted with
  `GetProcessHandleCount` (two fewer than before the cancellation). Without the
  reap that test fails, so it is a real negative control.
- [O(requests) lookup per popped record] → Bounded by concurrent ring operations,
  typically a handful; a map can replace the list later without changing public
  behaviour.

## Migration Plan

No migration: no public header, function signature or build-script change, and
the strategies stay in place. Rollback is a revert of the change.