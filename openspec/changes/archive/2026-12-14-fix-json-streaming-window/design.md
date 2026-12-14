# Design

## Context

See `proposal.md` — Why, and the `json-parser` delta for the required behaviour. The
constraints that shape this design come from the executed spikes recorded in issue #30:

- `fun_json_next` mutates structural state as it scans. For an object key it clears
  `_expecting_key[d]` after `json_parse_string` returns `NO_ERROR` with
  `FUN_JSON_INCOMPLETE`; for object and array values it sets `_expecting_comma[d]`,
  `_expecting_value[d]` and `_expecting_key[d]` before returning the incomplete result.
  `fun_json_feed` then rewinds `_pos`, and the re-parse is rejected as
  `ERROR_CODE_JSON_UNEXPECTED_TOKEN`.
- `_save_pos == 0` doubles as "no pending token" in `fun_json_feed` and
  `fun_json_next`, so a pending token at offset 0 is unrepresentable — which also
  rules out compaction, since compacted windows always start at offset 0.
- `demos/gltf-parser` builds `-nostdlib -ffreestanding`. A whole-struct copy of
  `FunJsonState` compiles to a call to `memcpy` at the demo's Windows `-O0` build and
  fails to link under `-nostdlib`; `-Os` happens to inline it, so the design avoids
  struct copies entirely instead of depending on the optimizer. `memmove`/`memcpy` are
  therefore unavailable in `src/json`.

Measurement reference: driving only `fun_json_init`/`fun_json_feed`/`fun_json_next`
with a growable buffer reproduces the failure at 64-, 16- and 7-byte chunks, while the
`demos/gltf-parser` binary exits `-1073741819` (`0xC0000005`) on `58aee64`.

## Goals / Non-Goals

**Goals:**

- Make chunked parsing produce the same token stream as a one-shot parse at any chunk
  size, with a bounded and compactable window.
- Keep the JSON module allocation-free and stdlib-free, including under
  `-nostdlib -ffreestanding`.
- Give `fun_json_feed` and the new window compaction a specified, testable contract.
- Make the bundled `Sponza.gltf` demo a truthful streaming example whose counts match an
  independent parse of the same file.

**Non-Goals:**

- No change to non-streaming `fun_json_next` output for valid documents, and no modified
  existing requirements. Malformed input that previously depended on stale per-depth state
  or was wrongly accepted (a colon-less member such as `{"x""v"}`, a repeated colon such
  as `{"a"::1}`) is now rejected deterministically; those are fixes, not preserved
  behaviour.
- No heap allocation, no ownership transfer of the parse buffer, no new buffer
  management API beyond a retained-count return.
- No `stream` module changes (#18 slice 4b); the demo works with the current stream API.
- No change to other demos or modules.

## Decisions

### Snapshot and restore only the six scalars at the entry depth

`fun_json_next` records, at entry, `_pos`, `_in_array[d]`, `_expecting_key[d]`,
`_expecting_value[d]`, `_expecting_comma[d]` and `_array_index[d]` for the depth at
entry. On a `FUN_JSON_INCOMPLETE` result in streaming mode it restores exactly those six
values, sets `_pending`, and records the resume offset in `_save_pos` — the rolled-back
`_pos`, which is at or before the incomplete token's first byte (a boundary after a `,`
rolls back onto the comma).

`_depth` is deliberately not part of the rollback: it can never change on an
`INCOMPLETE` path, because only `json_object`/`json_array` increment it and both return
a complete token. The six fields above are the full set.

Only the entry depth is touched because the scan never mutates another depth's flags
before an incomplete result — it descends and returns without unwinding. Restoring
`_array_index[d]` is required because `_pos` is rolled back to before the `,` branch,
so that branch executes again on the re-parse and its `_array_index[d]++` must be
undone too; without it the third element of an array is reported with `idx=3` instead
of `idx=2` (reproduced with 7-byte chunks and compaction).

The snapshot is taken only in streaming mode (`_streaming && depth <=
FUN_JSON_MAX_DEPTH`): rollback never applies to a non-streaming parse, and an
unconditional per-depth read would touch slots a fabricated state never initialised.
`fun_json_for_each`'s state initialises only the slot at its start depth, so a
mismatched closer that pops the depth leaves deeper slots holding uninitialised values
(UB reproduced under `-fsanitize=bool`). Gating the read keeps the "no flag or index is
read uninitialised" invariant true for fabricated states and costs nothing, because the
rollback path is unreachable when `_streaming` is false.

Alternatives rejected:

- **Whole-struct copy (`FunJsonState snap = *state;`)** — scalar-equivalent and simpler
  to read, but compiles to a `memcpy` call at `-O0` and fails to link in the freestanding
  demo. Prohibited by the no-stdlib constraint.
- **Re-scan from the container start on every feed** — correct but quadratic on a
  175,749-byte document and it discards the whole point of a bounded window.
- **A separate per-depth shadow array in the state** — doubles a 32-entry structure for
  no benefit; the entry-depth scalars are enough.

The six-field list is the contract: any future structural field added to `FunJsonState`
that a scan can mutate before returning `FUN_JSON_INCOMPLETE` must join the snapshot,
which is why the chunked-equivalence test sweeps several chunk sizes rather than one.

### `_pending` replaces the `_save_pos > 0` sentinel

Add `bool _pending` to `FunJsonState`. `fun_json_next` and `fun_json_feed` test
`_pending` instead of `_save_pos > 0`, so offset 0 is a legal pending-token position.
`_save_pos` is the rolled-back cursor recorded at rollback, at or before the pending
token's first byte, and is only read when `_pending` is true. A successful resume clears
`_pending` and resets `_save_pos` to 0, so the state cannot look pending after the token
is delivered.

`fun_json_init` must initialise `_pending = false` alongside its existing `_save_pos = 0`
and `_streaming = false` resets. Without that, every existing `fun_json_init` caller
reads an uninitialised bool and `fun_json_feed` may wrongly rewind `_pos`.

Alternative rejected: making `_save_pos` signed with `-1` as the sentinel. It changes
the width/ABI of a public struct field and still leaves "started at 0" vs "unset"
encoded in one value rather than stated as two facts.

### `fun_json_next` writes nothing until a token completes

The tokenizer's current parse is read-only: it indexes into `_data` and never stores
into it before a token is delivered complete, which is exactly what makes the scalar
rollback idempotent. `fun_json_next` MUST NOT write into the buffer before a token
completes; if in-place unescaping or NUL-termination is ever added, the rollback point
must account for the bytes already rewritten.

### Known pre-existing divergences (out of scope)

- **NUL-termination and in-place unescaping.** The existing spec's scenarios describe
  intended behaviour that `src/json/tokenizer.c` does not implement today (the `"\u0041"`
  test only asserts length). This change adds requirements and does not touch those
  existing requirements.
- **Mismatched container closers are accepted.** The `}` branch does not consult
  `_in_array[dc(state)]` and neither does `]`, so `}` closes an array and `]` closes an
  object: a balanced mismatch such as `[1,2}` is accepted, and the glTF demo exits 0 on
  it. This is pre-existing and affects one-shot and chunked parses identically, so it
  stays out of scope. The demo's end-of-input check proves I/O completeness — the whole
  file was read and the retained window is empty — not JSON well-formedness.

### `fun_json_compact` shifts the window and returns the retained count

`uint64_tResult fun_json_compact(FunJsonState *state)` copies bytes from the first
still-needed offset to offset 0, where that offset is `_save_pos` when a token is
pending and `_pos` otherwise. It updates `_pos`, `_len` (and `_save_pos` when pending)
and returns the retained byte count. The shift is a forward byte loop, never
`memmove`/`memcpy`.

### The caller owns the window bound

After `fun_json_compact` returns `r`, the caller appends new bytes at offset `r` and
calls `fun_json_feed(state, r + n)` for the `n` appended bytes. `FunJsonState` carries no
capacity, so `new_len` is a caller assertion the module cannot verify; the caller must
pass a length that fits its allocation.

Growth is therefore a caller rule, and it is `retained + bytes_read > capacity` — not
`retained == capacity`, which misses the whole band between `capacity - bytes_read` and
`capacity`. `demos/gltf-parser` doubles the window with `fun_memory_reallocate` when that
condition holds. Copying a read buffer into the window must also avoid `memcpy` in this
`-nostdlib` demo: use `fun_memory_copy` from `include/fundamental/memory/memory.h`, which
the demo already links, or a byte loop.

Alternatives rejected:

- **Caller-side compaction (copy the tail itself)** — every caller would have to know
  the pending position to preserve a split token, duplicating private state; the offset
  is only knowable inside the module.
- **`memmove`-based shift** — `memcpy`/`memmove` symbols are unavailable to the
  freestanding build; a forward copy is also correct because the destination never
  overtakes the source.
- **Growing the buffer inside the library** — violates the no-heap / caller-owned-buffer
  contract.

Compaction invalidates previously yielded `token.value` pointers, because the bytes move.
The contract is "consume or copy before compacting", which is why the demo counts tokens
as it yields them rather than collecting pointers.

### State initialisation is explicit, field by field

`fun_json_init` sets `_pending = false`, `_save_pos = 0` and `_streaming = false`.
Every internally fabricated `FunJsonState` — `json_query_scan`, `fun_json_for_each`, the
number and string array extractors, `fun_json_init_at_path` — initialises those same
three fields explicitly rather than relying on stack contents. A non-streaming scan then
reports `ERROR_CODE_JSON_UNTERMINATED_STRING` instead of leaking an `INCOMPLETE` result
from uninitialised memory.

Both container entry points also initialise their own depth slots: `json_array` sets all
four per-depth flags, and `json_object` sets all four flags plus `_array_index[dc] = 0`.
Object-level tokens therefore report `array_index == 0` deterministically and array
elements keep their real index. Previously `json_array` left `_expecting_key` and
`json_object` left `_array_index` untouched, so both were stale stack content; the
streaming snapshot reads `_array_index[d]` on every call, so that gap was live.

`json_object`/`json_array` also check `FUN_JSON_MAX_DEPTH` before incrementing `_depth`,
so `fun_json_next`'s `json_set_token_ctx` after a `NESTING_TOO_DEEP` result cannot index
a per-depth slot past `FUN_JSON_MAX_DEPTH`. The observable behaviour is unchanged: the
same `ERROR_CODE_JSON_NESTING_TOO_DEEP` (273) at the same call and identical tokens for
valid documents; `_depth` simply can no longer end up at 33.

Path initialisation needs two boundary guards, because its faults are a read past the
buffer and a write outside the depth arrays, not a single missing target:

- **`json_query_scan` cursor re-check** (`tokenizer.c` ~573-583): after the whitespace
  skip, if `_pos == _len` it must return `ERROR_RESULT_JSON_PARSE_ERROR` instead of
  evaluating `_data[_pos]`. Today that read is one byte past a non-NUL-terminated
  buffer, which is why `fun_json_init_at_path(&st, "   ", 3, "a", &base)` returns 270
  rather than a path error.
- **`fun_json_init_at_path` container check** (`tokenizer.c` ~1052-1075): when the scan
  did not land inside a container (`token.depth == 0`, i.e. an empty path over a
  top-level scalar such as `42`, `"x"` or `true`), it must return
  `ERROR_RESULT_JSON_PATH_NOT_FOUND` before any `dc(state)`-indexed write. Without the
  guard, `_array_index[UINT64_MAX] = 0` wraps to the eight bytes immediately before
  `_array_index` — exactly `_depth` — so the observed `NO_ERROR` with `_depth == 0` is
  the out-of-bounds write itself, not evidence that the call was safe.

A non-empty missing path is already safe: the scan returns
`ERROR_RESULT_JSON_PATH_NOT_FOUND` at `tokenizer.c:599-604`/`620-622` and never reaches
`FUN_JSON_TOKEN_END`.

### Root scalars need a trailing delimiter in streaming mode

A root scalar whose last digit is the final byte of the window is always
`FUN_JSON_INCOMPLETE` in streaming mode: the entry guard cannot know whether further
digits follow, so the scalar completes only once a delimiter or whitespace follows it in
the fed window. This is pre-existing guard behaviour, not a regression — a file
containing only `42` never completes. The demo therefore reports end-of-input as
"incomplete" rather than "truncated", a message that covers both a truncated document and
an unterminated root scalar.

### Demo: separate read buffer and bounded parse window

`demos/gltf-parser/demo.c` gets a 4 KiB read buffer for the stream and a 64 KiB parse
window. Each read's result is checked **before** `bytes_read` is used: the current loop
tests the uninitialised `bytes_read` first (`demo.c:63-69`), so a failed read silently
ends the parse and exits 0. A read failure must destroy the stream and free both buffers,
then exit non-zero. On success, the bytes are copied into the window at the retained
offset (via `fun_memory_copy` or a byte loop — the demo is `-nostdlib`, so no `memcpy`),
then `fun_json_feed(state, retained + bytes_read)` is called and its error result checked.
Tokens are consumed until `INCOMPLETE`/`END`, then `fun_json_compact` runs, then the
window grows by doubling with `fun_memory_reallocate` when
`retained + next_bytes_read > capacity`. A parse error (from `fun_json_next` or
`fun_json_feed`) aborts the demo with a non-zero exit instead of continuing. No caller
assigns `state._len` directly. `chunks` increments only after the `bytes_read == 0` break,
keeping the count at 43. Exit 0 reports I/O completeness — the whole file was read and
the retained window is empty — not JSON well-formedness. The end-of-input failure message
says "incomplete" rather than "truncated", covering both a truncated document and an
unterminated root scalar (see "Root scalars need a trailing delimiter in streaming
mode").

The demo also prints the previously unused "objects (ends)" counter, removing the
`-Wall` warning, and its stale "167KB" header comment is corrected to the actual
175,749 bytes (171.6 KiB).

Alternative rejected: parsing the whole 175,749-byte file in one buffer. It fixes the
crash but leaves the demo claiming to stream, and it would not exercise the new window.

### Spec delta is ADDED-only

The delta adds requirements and does not touch the existing `json-parser` requirements.
It cannot claim those requirements already describe the current code: the tokenizer's
parse is read-only, so the NUL-termination and in-place unescaping scenarios are a
pre-existing divergence left outside this change (see "`fun_json_next` writes nothing
until a token completes"). Read-only parsing is what makes the rollback idempotent, and
the "value pointers valid" scenario's "as long as the buffer is not freed or overwritten"
wording is what the compaction caveat relies on.

## Risks / Trade-offs

- **A future structural field is missed by the scalar snapshot** → chunked-equivalence
  tests at 1/7/16/64 bytes and the small-window compaction test fail loudly; the
  snapshot field list is documented above.
- **Compaction invalidates values a caller still holds** → the spec scenario and the
  demo's consume-as-you-go loop make the rule explicit.
- **Retained bytes can exceed the remaining capacity** → the caller grows before
  appending when `retained + bytes_read > capacity`; the demo doubles with
  `fun_memory_reallocate` and the retained-count return makes the condition observable.
- **Streaming `TOKEN_END` also means "window drained"** → callers decide between drained
  and finished from their own input state; the demo loops until the stream reports EOF
  and the spec states the rule.
- **Per-chunk copy cost is O(retained)** → a 64 KiB window with 4 KiB reads copies at
  most one pending-token tail per chunk; measured 43 chunks for 175,749 bytes, so it is
  not a throughput concern here.
- **Freestanding link regression** → the demo's own build scripts use
  `-nostdlib -ffreestanding`; building the demo on both platforms is part of verification.

## Migration Plan

- Additive API (`_pending`, `fun_json_compact`); no caller changes required to keep
  existing behaviour. Callers that want bounded windows adopt `fun_json_compact` after
  each token batch.
- The demo is updated in the same change, so the documented example never lags the API.
- No data migration. Rollback is reverting the commit; the added struct field and
  function are not persisted anywhere.

## Open Questions

None.