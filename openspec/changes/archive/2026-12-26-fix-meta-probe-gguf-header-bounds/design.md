# Design

## Context

`demos/meta-probe/main.c` walks the GGUF metadata (kv) header with its own
`le32`/`le64` helpers and unbounded `p += len` advances, and copies each key and
string value into a fixed `char msg[256]` stack buffer with a `klen`- or
`sl`-bounded loop. `demos/gguf-probe/main.c` already solves the same problem for
its own walk: a `Cursor { const uint8_t *p, *end; }` reader with
`cur_fits`/`cur_u32`/`cur_u64`/`cur_bytes`/`cur_skip`/`skip_value`, a
`bounded_name` helper that copies at most `cap - 1` bytes and NUL-terminates, a
`fail:` label that reports a walk past the mapping, and an `argv[1]` path
override. `fun_gguf_get_file_base` and `fun_gguf_get_file_size` expose the
mapping, and `fun_gguf_open` already rejects a file whose own table walk is
inconsistent — the crash is in the demo's own unbounded copies, not the mapping
read. `fun_gguf_open` ACCEPTS a file whose metadata key or string value is
256 bytes or longer: it only bounds each length against the mapping
(src/gguf/gguf.c:349-364; the string-value length is bounded in `skip_str`,
gguf.c:46-55, reached via `skip_value`) and imposes no cap, so an oversized key
or value reaches the demo's own copies. This is what makes the crafted-fixture
scenarios valid. See proposal.md for the motivation.

## Goals / Non-Goals

**Goals:**

- No key or string-value copy in `meta-probe` writes past its fixed buffer.
- The kv walk checks every advance against the mapping end, so it can never
  read past the mapping (defensive; a malformed file is rejected earlier by
  `fun_gguf_open`, which bounds the whole table).
- The normal-case output format is preserved for valid ASCII metadata.
- An optional `argv[1]` path override mirrors `gguf-probe`.

**Non-Goals:**

- No change to `src/gguf` or `demos/gguf-probe`.
- No new public API.
- No tensor-table walk — `meta-probe` walks only the kv header.

## Decisions

### 1. Port the gguf-probe reader and helper verbatim

The `Cursor` reader and its accessors (`cur_fits`, `cur_u32`, `cur_u64`,
`cur_bytes`, `cur_skip`, `skip_str`) plus `skip_value` and `bounded_name` are
copied from `demos/gguf-probe/main.c` into `demos/meta-probe/main.c` rather
than a hand-rolled bounds check. This keeps the two demos reading the format
identically and reuses an already-proven pattern. The existing local
`le16`/`le32`/`le64` stay (they are also what `gguf-probe` keeps).

Alternative: write a minimal `if (klen + 8 > fsize - offset)` guard around each
advance. Rejected because it re-implements a subset of the cursor and would
drift from `gguf-probe` as both evolve.

### 2. Bound every copy through `bounded_name`

Each key copy (`for j < klen msg[j] = ...`) and string-value copy
(`for j < sl msg[j] = ...`) becomes a call to `bounded_name(p, len, msg,
sizeof(msg))`, which copies `min(len, sizeof(msg) - 1)` bytes, NUL-terminates,
and substitutes `.` for control and non-ASCII bytes. The old code substituted
`?` for bytes outside `[0x20, 0x7F)`; for valid ASCII keys and values the two
are identical, so the normal-case field format is unchanged. An oversized key
or value is truncated rather than faulting.

### 3. Walk the header with the cursor and read values for printing

The fixed header read (`n_kv = le64(p + 16)` then `p += 24`) is replaced with
`cur_u32`/`cur_u32`/`cur_u64`/`cur_u64` reads of magic, version, tensor count
and kv count, and every kv advance is routed through the cursor so it is
bounded by `fun_gguf_get_file_size`. Because the probe prints values, the walk
READS each value body rather than skipping it (except arrays, which print a
blank line today):

- Scalars: `cur_bytes(c, n, &vp)` reads 1 byte (types 0/1/7), 2 bytes (2/3),
  4 bytes (4/5/6) or 8 bytes (10/11/12) into `vp`, then the existing
  `le16`/`le32`/byte logic prints the value; the 8-byte types advance without
  printing extra text, as today.
- Strings (type 8): `cur_u64` for the length, `cur_bytes` for the body, then
  `bounded_name` into `msg`.
- Arrays (type 9): `skip_value` (the demo prints a blank line for arrays,
  exactly as it does now).

A `fail:` label (mirroring `gguf-probe`) prints `Malformed file: table walk ran
past the mapping`, closes the GGUF handle and returns 1. It is a defensive
guard and is unreachable for a file `fun_gguf_open` accepts, because
`fun_gguf_open` already validates the whole kv+tensor table
(src/gguf/gguf.c:349-408) with the same checks the cursor ports; it only fires
if the demo's walk ever drifts from the parser's. `fun_gguf_open` still runs
first and its rejection path is unchanged.

### 4. Optional path override

`cli_main` selects the model path the same way `gguf-probe` does: a
`#define DEFAULT_MODEL "../../models/openai_gpt-oss-20b-MXFP4.gguf"` and
`path = (argc > 1 && argv[1] && argv[1][0]) ? argv[1] : DEFAULT_MODEL`, passed
to `fun_gguf_open`. This lets crafted fixtures be probed without editing the
source.

### 5. Demo validator detects the entry point

`demos/validate-demo.bat` and `demos/validate-demo.sh` hardcode the demo entry
point as `demo.c`, so a `main.c` demo reports `[ERROR] demo.c not found` and
can never reach task 4.2's "no issues" exit. Four demos use `main.c`:
`meta-probe`, `gguf-probe`, `gpt-demo` and `bignumber-calc`. Both scripts gain
the same detection rule:

- select `demo.c` if it exists, else `main.c` if it exists, else report an
  error (`[ERROR] No demo entry point (demo.c or main.c) found in current
  directory`) and fail;
- route the wrong-pattern checks (`fun_file_read(`, `src/file/file.c`,
  `arch/filesystem/.../file.c`) and the header-reference check to the selected
  file via a `SRC` variable (empty `SRC` skips them), not the literal `demo.c`;
- the build-script source-reference check is unchanged (it walks the build
  script, not an entry point).

Renaming the four `main.c` files to `demo.c` was rejected: it would still leave
the other three broken, and would diverge `meta-probe` from its sibling
`gguf-probe`.

## Risks / Trade-offs

- [Output format for non-ASCII/control bytes changes from `?` to `.`] →
  Mitigation: valid ASCII metadata is byte-for-byte unchanged; the change
  matches `gguf-probe` and is covered by the valid-fixture regression scenario.
- [The exact offending field in the real 12 GB model is unconfirmed (model not
  present locally)] → Mitigation: the defect class and the 0xC0000005 exit code
  are proven with crafted fixtures driven through the real demo binary; the fix
  binds both copies regardless of which field triggers it.
- [meta-probe has only a Windows build script] → Mitigation: verify with
  `build-windows-amd64.bat` plus the crafted fixtures, and leave the source
  portable (it uses only `stdint.h`/`stddef.h`, like `gguf-probe`).
- [The `.bat` header check extracts `tokens=2 delims=<>`, so it sees only
  angle-bracket `#include <...>` lines and quoted includes are a pre-existing
  no-op] → Mitigation: out of scope — the header check keeps its existing
  extraction behavior and is only re-routed to the detected entry point.

## Verification fixtures

The three fixtures in task 4.1 are not checked in; they are crafted on demand
with the GGUF header layout (all integers little-endian), mirroring the `put_*`
conventions of the gguf malformed suite:

- header: 4-byte `"GGUF"` magic, `u32` version = 3, `u64` tensor_count = 0,
  `u64` kv_count = N.
- each kv entry: `u64` key_len, key bytes, `u32` value_type, then the value: a
  numeric value is its width in bytes; a string value (type 8) is a `u64`
  length followed by that many bytes.

The three fixtures:

- control: 2 entries — key `test.count` (u32 value = 24) and key `general.name`
  (string value `"GPT-OSS-20B"`).
- 600-byte key: 1 entry — 600 `k` bytes as the key, `u32` value_type, 4-byte
  value.
- 600-byte string value: 2 entries — key `general.name` (short string), then
  key `tokenizer.chat_template` (type 8) with 600 `x` bytes.

## Migration Plan

None — demo-only change; no public API, data or build-script migration.