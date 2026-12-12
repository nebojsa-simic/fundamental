# Design

## Context

See `proposal.md` — Why. The relevant current state:

- `Path` is `{ const char **components; size_t count; bool is_absolute; }`. The library cannot know the size of `components`, so `src/filesystem/path.c` caps writes at `FUN_PATH_MAX_COMPONENTS` (256). Callers with smaller arrays overflow (issue #10, spike reproduced).
- `fun_path_join()` silently truncates at 256; `fun_path_normalize()` silently truncates into a private `const char *temp_components[256]`; `fun_path_get_parent()`/`get_filename()` write without any bound.
- `fun_path_from_cstr()` is a header inline. Its copy loop is `while (path[len] && len < buf_size - 1)`, so `buf_size == 0` underflows to `SIZE_MAX` (spike reproduced an out-of-bounds copy), and oversized paths are silently truncated.
- Read-only Path consumers (`directory.c`, `file_create.c`, `file_exists.c`, `file_size.c`, `walk.c`) iterate `path.count` without checking any storage bound. `walk.c` is also a Path *producer*: it fills `FileEntry.path` field-by-field.
- `fun_path_to_string()` writes `"."`/`"\0"` (two bytes) for an empty path without checking `buffer_size`.
- Two consumer trees must stay in sync: this repo and `fundamental-cli`, which vendors this library and has its own Path call sites that currently ignore every Path error result.

Constraints: C17, no stdlib in library code, gcc on Windows (MinGW) and Linux, all public behavior specified in `openspec/specs/path-type/spec.md`.

## Goals / Non-Goals

**Goals**

- Make the bound explicit and impossible to overflow: a caller with N slots can never have more than N pointers written.
- Keep the change mechanical for callers: one field to set at construction.
- Make failure all-or-nothing for the destination *and* the mutable input buffer, so a failed call cannot be mistaken for a shorter path.
- Make a lying Path (`count > capacity`) fail before any component dereference, in every public converter, producer input, and OS boundary.
- Keep `count`/`is_absolute` semantics unchanged; `capacity` is orthogonal.

**Non-Goals**

- Redesigning `walk.c`'s private component parser. Only its produced `FileEntry.path.capacity` and its input validation change.
- Changing the config value-truncation (#14) or env-pool (#13) issues.
- Providing allocation or a "required capacity" out-parameter; callers own their arrays by design.

## Decisions

### 1. `capacity` lives in `Path`, appended last

```c
typedef struct {
    const char **components;
    size_t count;
    bool is_absolute;
    size_t capacity;   /* pointer slots available in components */
} Path;
```

Appending it (rather than inserting it) preserves the meaning of existing three-field positional initializers for `count`/`is_absolute`; they compile and yield `capacity == 0`. Designated initializers that omit it also yield 0. This avoids a silent field-shift where `0` would land in `count`.

Field-by-field construction (as in `walk.c`) is not covered by that aggregate rule, so every producer that assembles a `Path` manually must assign `capacity` explicitly (Decision 7).

*Alternatives considered:* (a) explicit `size_t capacity` parameter on every function — compile-time forcing, but every signature and call site changes and the struct still lies about its own storage; (b) keep only `FUN_PATH_MAX_COMPONENTS` and document — that is the status quo after `f5bea66` and leaves the trap; (c) `capacity` first in the struct — positional initializers would silently misassign `count`.

### 2. `capacity == 0` means zero writable slots (fail closed)

A destination that declares no slots cannot receive components; the operation returns `ERROR_CODE_BUFFER_TOO_SMALL`. Rationale: the only alternative, treating 0 as "use 256", re-creates the overflow for any caller that forgets the field, which is exactly the mistake issue #10 is about. Zero capacity is not a special mode — it is simply an array with no slots.

Representation: a zero-capacity *destination* may have `components == NULL`; because it can accept no components, any non-empty result returns `BUFFER_TOO_SMALL` before the pointer is examined. A destination with `components == NULL` and `capacity > 0` is `NULL_POINTER` regardless of the result. A non-empty *input* Path (`count > 0`) with `components == NULL` is a `NULL_POINTER` error. A destination's `count` is ignored (it is an output). `fun_path_is_valid()` keeps returning `false` for any Path with `components == NULL` (including the empty shape), while `fun_path_to_string()` keeps rendering an empty NULL-component Path as `.`, as today.

### 3. All-or-nothing writes, measured before writing

Each producer validates its inputs first (Decision 5), then measures the result count without writing, checks it against `capacity`, and only then writes. On failure the destination Path (array, `count`, `is_absolute`) is untouched, and so is the caller's mutable input string for `from_string`; a caller that ignores the error cannot act on a partial path. This is deliberately not `snprintf`-style truncation. (`fun_path_from_cstr`'s scratch buffer is the copy target, so it is not covered by the "input string unchanged" rule; see Decision 6.)

- `from_string`: count non-empty segments in a scan; on success, NUL-terminate segments while filling.
- `join`: simulate base copy + relative application (`..` pops, `.` skipped) to get the result count; then fill.
- `normalize`: same simulation without the private `temp_components[256]`; write directly into the output. Both array aliasing (output array == input array) and struct aliasing (`fun_path_normalize(p, &p)`) are supported: the input fields are copied into locals before the output is reset, and the write index never exceeds the read index.
- `get_parent`: result count is `count > 0 ? count - 1 : 0`.
- `get_filename`: result count is `count > 0 ? 1 : 0`.

*Alternative considered:* write until capacity then return the error (snprintf-like). Rejected: partial output is easy to misuse, and two-pass measurement is cheap for path-sized arrays.

### 4. `FUN_PATH_MAX_COMPONENTS` stays as a sizing helper, not a bound

Remove every read of the macro from `src/filesystem/path.c`. Keep the macro defined and documented as the recommended array size for call sites that must accept arbitrary path depth (archive extraction, config, TLS roots), where an arbitrary fixed number is unavoidable. Those call sites set `.capacity` from the same constant with a `_Static_assert` at each declaration. Walk frames use their own `FUN_WALK_MAX_COMPONENTS` bound and set `entry.path.capacity` from that. This preserves current depth behavior for library-internal paths while making the bound explicit and per-call-site.

### 5. Consistency validation: exit code and coverage

`count > capacity` is a `Path` that cannot be trusted. Every public entry point that dereferences components validates it first, in this order:

1. For an **input** Path: non-empty (`count > 0`) with `components == NULL` → `ERROR_CODE_NULL_POINTER` (matching today's `fun_path_to_string` behavior and the existing `{ NULL, 1, false }` tests).
2. For an **input** Path: `count > capacity` → `ERROR_CODE_PATH_INVALID`.
3. For a **destination** Path (its `count` is ignored): `capacity == 0` → `BUFFER_TOO_SMALL` for a non-empty result, checked before the pointer; then `components == NULL` with `capacity > 0` → `NULL_POINTER`; then a result larger than `capacity` → `BUFFER_TOO_SMALL`.

- `fun_path_is_valid()` → `false` (including `components == NULL` with `count == 0`).
- `fun_path_to_string()` → `ERROR_CODE_PATH_INVALID`; an empty NULL-component Path still renders `.`.
- `fun_path_get_component()` → `NULL` when `components == NULL` or `count > capacity`; otherwise `NULL` for `index >= count`.
- Producer inputs (`join`, `normalize`, `get_parent`, `get_filename`) → `ERROR_CODE_PATH_INVALID`; no destination write.
- OS boundaries (`create_directory`, `remove_directory`, `list_directory`, `create_file`, `file_exists`, `directory_exists`, `path_exists`, `file_size`, `walk_init`) → `ERROR_CODE_PATH_INVALID` before any platform call. `file_exists.c` and `file_size.c` inherit the check through `fun_path_to_string`; `directory.c` and `file_create.c` add it to their private native-string converters.

Error codes stay distinct: `ERROR_CODE_PATH_INVALID` means the Path is internally inconsistent; `ERROR_CODE_BUFFER_TOO_SMALL` means the destination components array cannot hold the result; `ERROR_CODE_PATH_TOO_LONG` from the private converters in `directory.c`/`file_create.c` continues to mean the *native output string buffer* is too small, while `fun_path_to_string()` continues to return `ERROR_CODE_BUFFER_TOO_SMALL` for an undersized string buffer.

### 6. `fun_path_from_cstr` measures before copying and never truncates

```c
if (path == NULL || buf == NULL) return NULL_POINTER;
if (output == NULL) return NULL_POINTER;
if (buf_size == 0) return BUFFER_TOO_SMALL;

size_t len = 0;
while (path[len] != '\0')
    len++;
if (len + 1 > buf_size)
    return BUFFER_TOO_SMALL;      /* nothing copied */

for (size_t i = 0; i <= len; i++)
    buf[i] = path[i];
return fun_path_from_string(buf, output);
```

The length pass makes the "writes nothing on failure" criterion true for both zero and oversized `buf_size`. If the copy succeeds but the destination array has too few slots, `from_string` reports `BUFFER_TOO_SMALL` and leaves the destination array untouched; the scratch buffer then contains the copied path, which is allowed. No truncation: a path that does not fit is an error.

### 7. `walk.c` is a producer and must set capacity

`FunWalkFrame`/`FileEntry` assembly writes `components`, `count` and `is_absolute` directly. After the change it also sets `entry.path.capacity = FUN_WALK_MAX_COMPONENTS` (and `_Static_assert` that the frame array matches). `fun_filesystem_walk_init()` validates the incoming root Path with the same `count <= capacity` rule. A walk test asserts `entry.path.capacity == FUN_WALK_MAX_COMPONENTS` directly and also dereferences `entry.path` via `fun_path_to_string`, so removing the assignment cannot stay green by luck.

### 8. Migration, including consumer error handling

Update every in-repo writer and read-only Path construction, then the `fundamental-cli` consumer, in the same change. In the CLI, arrays that must accept arbitrary depth are sized from `FUN_PATH_MAX_COMPONENTS` (join outputs `+ 1`), and every `fun_path_*` result is checked; a failed conversion must not fall through to `fun_path_to_string()` producing `"."` and executing it. Fundamental-cli is a separate repository: its Path sites are updated as part of this loop and committed/pushed there per the user's decision. The vendored copy is regenerated with the repo's vendor script, and the smoke test gate is run.

## Risks / Trade-offs

- **[API break]** External code that omits `.capacity` and uses a Path as a destination now gets `ERROR_CODE_BUFFER_TOO_SMALL` instead of the old 256 behavior. → Documented in `path.h`; both known consumer trees are migrated here; the error is loud rather than silent corruption.
- **[Behavior change]** Deep paths that previously silently truncated (join/normalize) now fail. → Intended: a truncated path is incorrect. Library-internal arrays stay at 256 components, so current depth behavior is preserved where it matters.
- **[All-or-nothing cost]** Producers scan twice. → Path arrays are small; the second pass is O(components), not O(bytes).
- **[Aliasing in normalize]** Writing directly into the output could overwrite unread input if output aliases input. → Input fields are copied to locals first and the write index never exceeds the current read index; tests cover array and struct aliasing.
- **[Manual Path construction]** Any field-by-field producer outside `walk.c` that is missed leaves `capacity` indeterminate. → Every current producer is enumerated in tasks; `fun_path_is_valid` and converters reject an inconsistent Path rather than reading past it once the field is set, and the walk test asserts the produced capacity directly.
- **[CLI fail-open]** The consumer currently ignores Path errors; setting capacity without checking results could turn a deep path into `"."`. → Task 4 requires sizing from `FUN_PATH_MAX_COMPONENTS` and branching on errors before use.
- **[Struct growth]** `Path` grows by `sizeof(size_t)`. → No serialized form; struct is constructed in memory only.

## Migration Plan

1. Land the header + `path.c` contract with all in-repo producers/consumers updated, including `walk.c`.
2. Update `fundamental-cli` Path sites, error handling, vendor, and run its smoke test.
3. Rollback is a normal revert: the change is source-only and adds no storage or protocol.

## Open Questions

None.