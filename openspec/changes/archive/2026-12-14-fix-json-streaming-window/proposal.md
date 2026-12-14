# Proposal

## Why

The JSON module's streaming path (`fun_json_feed` + `fun_json_next`) is unusable and
undocumented: it commits structural state before a token is known to be complete, so
re-feeding a chunk re-parses a token against already-advanced state and fails with
`ERROR_CODE_JSON_UNEXPECTED_TOKEN`. Because `_save_pos` uses `0` as its "no pending
token" sentinel, a pending token at offset 0 is also indistinguishable from no pending
token, which rules out any bounded, compactable window. `demos/gltf-parser` exposes both
defects plus a third of its own: it feeds a growing length into a fixed 4 KiB allocation
and reads out of bounds (issue #30, exit `-1073741819` / `0xC0000005` on 58aee64).

## What Changes

- In `fun_json_next`, take a scalar snapshot of the structural state at entry depth
  (`_pos`, `_in_array[d]`, `_expecting_key[d]`, `_expecting_value[d]`,
  `_expecting_comma[d]`, `_array_index[d]`) and restore it when the token is
  `FUN_JSON_INCOMPLETE` in streaming mode, then record the pending offset.
- Add a `bool _pending` field to `FunJsonState`; `fun_json_feed` tests `_pending`
  instead of `_save_pos > 0`, so a pending token at offset 0 works.
- Add `uint64_tResult fun_json_compact(FunJsonState *state)`, which shifts the still
  needed bytes of the window to offset 0 and returns the retained byte count, so a
  caller can stream a document of unbounded size through a bounded buffer.
- Initialise `_streaming`, `_pending` and `_save_pos` in `fun_json_init` and in every
  internally fabricated `FunJsonState` (`json_query_scan`, `fun_json_for_each`,
  number/string array extractors, `fun_json_init_at_path`) so no caller or scan reads an
  uninitialised struct field.
- Initialise all four per-depth flags and `_array_index[dc]` in both container entry
  points (`json_array`, `json_object`); object-level tokens then report
  `array_index == 0` deterministically and array elements keep their real index.
- Reject an illegal colon in the `:` branch (`{"a"::1}`, `{"a":::1}`, `[1::2]`), which
  also bounds a pre-existing stack-exhaustion hazard: a document `{"a"` followed by about
  1,000,000 `:` previously recursed until the stack overflowed.
- Guard path initialisation at both boundaries: `json_query_scan` returns
  `ERROR_CODE_JSON_PARSE_ERROR` instead of reading `_data[_pos]` when `_pos == _len`
  after the whitespace skip, and `fun_json_init_at_path` returns
  `ERROR_CODE_JSON_PATH_NOT_FOUND` when the scan never landed inside a container, before
  any depth-indexed write. Both are reproduced pre-existing faults: a one-byte read past
  a non-NUL-terminated buffer on a whitespace-only document, and a write to
  `_array_index[UINT64_MAX]` that wraps onto `_depth` for an empty path over a top-level
  scalar.
- Rewrite `demos/gltf-parser/demo.c` to use a separate read buffer and a bounded parse
  window with `fun_json_compact` after each chunk, growing the window only when a token
  needs more room; it prints the ends counter that is currently set but unused.
- Spec the streaming feed contract, the compaction contract, the window caller protocol,
  the rollback-on-incomplete invariant, the state-initialisation invariant and
  illegal-colon rejection under the existing `json-parser` capability.

No `BREAKING` changes: `fun_json_feed` gains its missing contract, non-streaming
`fun_json_next` output for valid documents is unchanged, and `_pending`/`fun_json_compact`
are source-compatible additions. Malformed input that previously depended on stale
per-depth state or was wrongly accepted (a colon-less member, a repeated colon) is now
rejected, which is a fix rather than a compatibility break. Adding a struct field does
change the binary layout of `FunJsonState`, which is expected for a vendored, rebuilt copy
(`fundamental-cli` vendors the sources and compiles them).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `json-parser`: new requirements only — the streaming feed contract (incomplete
  tokens across chunk boundaries), `fun_json_compact` window compaction and caller
  protocol, the rollback-on-incomplete state invariant, the state-initialisation
  invariant, illegal-colon rejection and the path-initialisation guard. Existing
  requirements are not modified.

## Impact

- `src/json/tokenizer.c`: scalar structural rollback, `_pending`, `fun_json_compact`,
  `fun_json_init` and fabricated-state initialisation, per-depth initialisation in
  `json_array`/`json_object`, illegal-colon rejection, `fun_json_init_at_path` guard.
- `include/fundamental/json/json.h`: `_pending` field, `fun_json_compact` declaration.
- `tests/json/test_json.c`: streaming equivalence, compaction and caller offset,
  pending-at-offset-0, value-pointer invalidation and state-initialisation cases
  (build scripts already compile `tokenizer.c`).
- `demos/gltf-parser/demo.c`: measured rewrite; acceptance counts on `Sponza.gltf`.
- Constraint: no `memcpy`/`memmove` — a whole-struct snapshot compiles to a `memcpy`
  call and fails to link in the `-nostdlib -ffreestanding` demos, so rollback stays
  scalar and the window shift is a plain byte loop. No stdlib dependency in `src/` or
  `include/`.
- Out of scope: the `stream` module rewrite (#18 slice 4b); non-streaming
  `fun_json_next` token output for valid documents; the pre-existing acceptance of
  mismatched container closers (`[1,2}`); other demos and modules.