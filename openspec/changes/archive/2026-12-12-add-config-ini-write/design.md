# Design

## Context

See `proposal.md` — Why. The constraints that shape the approach:

- `fun_ini_parse()` (`src/config/iniParser.c`) is destructive: it overwrites
  `=`, `\r` and `\n` with NUL and stores `char *` values that point into that
  same buffer. **The parse buffer cannot be saved back.** (Explore spike: on a
  real file, 25 NUL bytes were inserted and 92 bytes mutated.)
- `fun_ini_parse()` also trims trailing spaces/tabs and strips one surrounding
  pair of double quotes, so "the value token" already has a precise, testable
  definition. The write path must reuse it, not invent another.
- `fun_ini_parse()` skips lines that contain no `=`; the write path must do the
  same or it would "match" a malformed line.
- `Config` keeps the INI bytes and maps but not the file path, and the load path
  builds `{exe_dir}/{app_name}.ini` locally, then discards it.
- The config arch unit (`arch/config/{windows-amd64,linux-amd64}/env.c`) has
  `fun_platform_read_text_file()` only; there is no synchronous write primitive
  and no size query.
- The Linux arch unit, `src/config/config.c` and `src/config/iniParser.c` are
  compiled into `-nostdlib -ffreestanding` demos
  (`demos/shutdown`, `demos/logging`), so neither the Linux primitives nor the
  transform may use libc: no `stat`/`open`/`write`/`errno`, no `memmove`/
  `memcpy`/`memcmp`. Overlapping (memmove-like) copies go through
  `fun_memory_copy()`, which the arch memory unit implements overlap-safely.
- `fun_platform_read_text_file()` **silently truncates** at the caller's limit:
  a 70 000-byte file read with `max_size = 65536` returns success with
  `bytes_read == 65536`. Writing back what was read would destroy the tail.

Explore spike findings (throwaway programs, now discarded):

1. Destroying the parse buffer makes any "save what we parsed" approach
   impossible.
2. The read primitive returns mixed CRLF/LF **byte-exactly**, and a binary
   `WriteFile`/`write()` of those bytes round-trips byte-exactly on Windows and
   on Linux (verified in WSL Fedora: 73/73 bytes, CRLF preserved).
3. In-place span replacement changes exactly one line, leaves the first
   duplicate and `fundamental_extra` untouched, and preserves `CFLAGS =
   -DFOO=1`.
4. Appending uses the dominant CRLF and terminates an unterminated last line.
5. An identical value is a no-op.
6. A fixture next to the test executable loads via `fun_config_load()` and
   survives read-transform-write.
7. `"hi"` written as `""hi""` reads back as `"hi"`.
8. A missing file is never created when the write path opens without a create
   flag (`CreateFileA`/`open` both return "not found").

## Goals / Non-Goals

**Goals:**

- One public function that updates or appends a single key and reports which.
- Byte-identical preservation of everything except the target value token.
- A write never creates a missing file; failures detected before the platform
  write leave the file byte-identical.
- Testable end-to-end on Windows and Linux with a real file on disk.

**Non-Goals:**

- Atomic replacement (temp file + rename), file locking, concurrent-writer
  coordination, and durability flushing.
- Section semantics, changes to INI lookup, or refreshing the in-memory view.
- UTF-8 BOM handling; a BOM stays part of the first line as it does today.
- Byte-range patching of the file on disk.

## Decisions

### D1 — Take a pristine read of the file at write time

The write path reads the file again into a scratch buffer immediately before
transforming it, instead of keeping a pristine copy in `Config` from load time.

- Alternatives: keep a second 64 KB pristine buffer in `Config` (doubles memory,
  and still needs a size check because the parse buffer may hold a truncated
  read); patch the parse buffer (impossible — finding 1).
- Rationale: no extra resident memory, the write always reflects the current
  bytes on disk, and the destructive buffer stays read-only for writes.

The write path allocates one scratch buffer with
`fun_memory_allocate(CONFIG_INI_BUFFER_SIZE + 1)` (the same allocation the load
path uses; a stack buffer would eat the freestanding stack budget), reads the
file into it, transforms it, writes it back and frees it on every return path.
A zero-byte read is a valid empty INI file, not a failure.

The transform shifts bytes in the scratch buffer with `fun_memory_copy()`,
which handles overlapping ranges like `memmove` while staying libc-free; it
handles value lengths that grow or shrink. The buffer is
`CONFIG_INI_BUFFER_SIZE + 1` bytes. The required output length is computed
before mutating anything; if it would exceed `CONFIG_INI_BUFFER_SIZE`, the call
returns `ERROR_CODE_BUFFER_TOO_SMALL` without touching the file. That covers
both a long new value and an append that no longer fits.

### D2 — Rewrite the whole file with one platform write call

After transforming the scratch buffer, write the entire buffer back with one
`fun_platform_write_text_file()` call. The observable requirement is "only the
target line changes", which is satisfied byte for byte; the syscall-level cost
is irrelevant for a manifest file.

- Alternatives: seek and write only the value, shifting the tail in place
  (partial writes leave a broken file and need the same rewrite fallback when
  the length changes); temp file + rename (out of scope, no existing primitive).
- Rationale: a single write is the smallest crash window available without
  atomic replacement; a failure inside that write can still leave a partially
  written file, which the Risks section records.

### D3 — Store the resolved INI path in `Config`

Add `char ini_path_buf[CONFIG_PATH_MAX]` and `bool ini_path_valid` to `Config`,
filled in `fun_config_load()` where the path is already built.

- Alternatives: recompute `{exe_dir}/{app_name}.ini` in the write path
  (duplicates path construction and can diverge); pass the path to the setter
  (leaks a lookup concern into every caller and breaks "the file it read").
- Rationale: single source of truth for "the file this Config read"; `Config`
  is documented as opaque, so field additions are source-compatible for API
  users.

`ini_path_valid` is `false` when no path could be built: executable-directory
lookup failed, or the generated `{app_name}.ini` name did not fit
`CONFIG_PATH_MAX` (today that branch leaves the filename empty, which would
make the joined path point at the executable directory — the write path must
never open that).

### D4 — Match with the reader's own line rules, update the last match

The transform scans lines exactly like the reader:

- The visible text ends at the first NUL byte, as `fun_ini_parse()` stops there;
  any bytes after that NUL are dead text and are carried along untouched when
  the buffer is rewritten, so no byte outside the value token is lost.
- `\n` ends a line; trailing `\r` bytes (and `\t`/spaces) are stripped from the
  key and value tokens the way `ini_trim()` does, and are preserved on disk.
- Leading spaces/tabs are skipped when classifying the line.
- Lines that are empty, start with `;`/`#`, or contain no `=` are skipped.
- The key is everything before the first `=`, trimmed on the right.
- The value span starts at the first non-space/tab after `=` and ends at the
  last non-space/tab (or `\r`) before the line ending. If the span is empty
  (`k =` or `k =   `), the new value is inserted at the span position, so `k =`
  + `v` yields `k =v` and `k =   ` + `v` yields `k =   v`; both read back as
  `v`.

The **last** matching line is updated, because the reader resolves duplicates
last-wins; updating an earlier duplicate would not change the read value.

- Alternatives: update the first match (silently ineffective with duplicates);
  update all matches (multiple changed lines, violating the one-line criterion).
- Rationale: "exactly one line changes" and "the read value follows the write"
  hold at the same time only for the effective duplicate. The one exception is
  an append to an unterminated last line (D7), where the previous line gains a
  terminator; that is not an added line and is covered by a spec scenario.

### D5 — Inline comments are value text

The dialect has no inline comments: `;` and `#` only start a comment at the
first non-space character of a line. So the value span runs to the end of the
line (trailing spaces/tabs excluded), and a `; comment` after a value is
replaced together with the value.

- Alternatives: treat whitespace + `;`/`#` as a preserved suffix — rejected in
  explore because the reader would keep returning the comment as part of the
  value, so the module would have two disagreeing definitions of the same line.
- Consequence: deliberate deviation from the issue's "trailing comments
  survive" bullet, recorded in `proposal.md` and in the spec delta.

### D6 — Pre-check size with a new arch query

Add `int fun_platform_get_file_size(const char *path, size_t *out_size)` with
the same contract style as the other platform helpers: `0` success, `-1` file
not found, `-2` other failure.

- Windows: `CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
  OPEN_EXISTING, ...)`, then `GetFileSizeEx`, then `CloseHandle`. The handle is
  what detects a missing file; `ERROR_FILE_NOT_FOUND`/`ERROR_PATH_NOT_FOUND` →
  `-1`, anything else → `-2`.
- Linux: `SYS_open` read-only, `SYS_lseek(fd, 0, SEEK_END)` for the size,
  `SYS_close`; a negative open result → `-1` (the unit has no errno), a negative
  seek → `-2`. The unit currently defines only `SYS_read`/`SYS_open`/
  `SYS_close`/`SYS_readlink`, so `SYS_write` (1), `SYS_lseek` (8), `SEEK_END`
  (2), `O_WRONLY` and `O_TRUNC` must be defined locally to keep `<fcntl.h>` and
  `<unistd.h>` out.

`fun_config_set_ini()` returns `ERROR_CODE_BUFFER_TOO_SMALL` when the file
exceeds `CONFIG_INI_BUFFER_SIZE`, `ERROR_CODE_CONFIG_INI_NOT_FOUND` for `-1` and
`ERROR_CODE_CONFIG_INI_WRITE_FAILED` for `-2`.

- Alternatives: extend `fun_platform_read_text_file()` with a truncation flag
  (changes a shared contract for one caller); grow the buffer (only moves the
  cliff).
- Rationale: the read primitive's silent truncation is a data-loss trap; a size
  query makes "never truncate" explicit and testable.

### D7 — Append formatting

Appended lines are `key = value` + the dominant line ending, where dominant is
CRLF when the file has at least one line ending and at least as many CRLF as
LF-only endings, and LF otherwise. If the buffer is non-empty and does not end
with `\n`, one dominant line ending is inserted first; an empty file gets no
leading line ending, so it becomes exactly one `key = value` line terminated by
LF.

- Alternatives: always platform-native EOL (would mix endings in a checked-in
  manifest); reuse the last line's ending (unstable on mixed files).
- Rationale: deterministic, matches the file's majority style, and "adds one
  line" stays true.

### D8 — Value encoding is minimal

Values are written verbatim; quoting is added only when needed to survive the
parser's quote stripping: if the value's first and last characters are both
`"`, write it wrapped in one more pair (`"hi"` → `""hi""`).

Values that the dialect cannot represent — leading or trailing space/tab (the
reader trims them), or any CR/LF — are rejected with
`ERROR_CODE_CONFIG_PARSE_ERROR`, so the round-trip guarantee is never silently
broken.

- Alternatives: always quote (a value containing quotes or a leading/trailing
  space would not round-trip); never quote (a fully quoted value loses its
  quotes); accept the loss (a success that drops bytes).
- Rationale: one rule, verified by finding 7, covers spaces, `=` and quotes,
  and the rejection keeps success meaningful.

### D9 — Result and error contract

`fun_config_set_ini()` returns `boolResult`: `error` is the outcome, `value`
answers "was an existing line updated?" (`false` = appended). NO_ERROR with
`value == true` covers both "updated" and "already equal, nothing written".

New codes: `ERROR_CODE_CONFIG_INI_NOT_FOUND` (223) when the INI file cannot be
read at write time — never present, deleted after load, deleted after the fresh
read, or no path was captured at load — and
`ERROR_CODE_CONFIG_INI_WRITE_FAILED` (224) for a platform write failure or an
unexpected size-query failure. Oversize reuses `ERROR_CODE_BUFFER_TOO_SMALL`;
unrepresentable keys and values reuse `ERROR_CODE_CONFIG_PARSE_ERROR`.

Key validation: non-empty, no leading/trailing space or tab, no `=`, no CR/LF,
must not begin with `;` or `#`. Value validation: no leading/trailing space or
tab, no CR/LF. Empty value is allowed.

- Alternatives: one generic "write failed" code (loses the acceptance
  criterion that failures are distinguishable); a dedicated enum result type
  (more surface for one flag).
- Rationale: every failure mode named in the spec maps to a distinct code, and
  the updated/appended distinction is a value, not an error.

### D10 — The platform write never creates a file

Signature: `int fun_platform_write_text_file(const char *path, const char
*data, size_t len)`; `0` success, `-1` file not found, `-2` other failure —
including a short or failed write.

- Windows: `CreateFileA(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, ...)`,
  `WriteFile`, then `SetEndOfFile` to drop any leftover tail when the new content
  is shorter. `ERROR_FILE_NOT_FOUND`/`ERROR_PATH_NOT_FOUND` → `-1`, anything
  else → `-2`.
- Linux (freestanding, raw syscalls like the rest of this unit):
  `SYS_open(path, O_WRONLY | O_TRUNC)` with locally defined `O_WRONLY`/`O_TRUNC`,
  a `SYS_write` loop, `SYS_close`. A negative open result → `-1`; a negative or
  short write → `-2`. No `O_CREAT`, no libc, no errno.

Not creating the file is a property of the primitive, not of call ordering: a
file deleted between the fresh read and the write fails instead of being
recreated. Truncation of an existing file that is being written remains
unavoidable without atomic replacement; it is an accepted, documented
limitation.

### D11 — Durability is out of scope

The write does not call `FlushFileBuffers`/`fsync`. Success means the new bytes
were handed to the operating system and the platform call reported no error;
crash-durability is the caller's choice via the file module's
`FILE_DURABILITY_SYNC` facilities.

## Risks / Trade-offs

- **Concurrent external modification is lost** (read → transform → write window)
  → no locking by design; the manifest is single-writer. Documented on the API.
- **A failure during the platform write leaves a partially written file** (no
  atomic replace) → only one write call is issued to keep the window minimal;
  pre-write failures are guaranteed byte-identical, and the module never
  creates a missing file. Atomic replacement explicitly out of scope.
- **Inline trailing comments are replaced** → documented deviation; whole-line
  comments are preserved and covered by a spec scenario.
- **Unrepresentable values are rejected** (leading/trailing space or tab,
  CR/LF) → `CONFIG_PARSE_ERROR`, never a silent partial write.
- **Files or results larger than `CONFIG_INI_BUFFER_SIZE` cannot be written** →
  explicit `BUFFER_TOO_SMALL`, file untouched. A future streaming transform can
  lift it.
- **`Config` grows by `CONFIG_PATH_MAX` bytes plus one flag**, including copies
  returned by `fun_config_get_global()` → accepted; the struct is documented as
  opaque and only read through accessors.
- **A UTF-8 BOM stays attached to the first key** (reader behaviour today) → a
  write to that first key will not match it; out of scope, unchanged.

## Migration Plan

Additive API; no migration. Existing readers and tests are unchanged, and the
new behaviour is opt-in by calling `fun_config_set_ini()`.