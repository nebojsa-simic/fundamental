# Design

## Context

See `proposal.md` - Why. Current state that shapes the implementation:

- `Config` (`include/fundamental/config/config.h`) currently holds three
  string→string maps (`cli_map`, `ini_map`, `env_map`) where keys/values are
  pointers to caller-owned characters. INI entries are per-entry heap copies
  freed by `fun_config_destroy()`; CLI and environment entries instead point
  into fixed 8 KiB pools (`cli_pool`, `env_pool`) and the environment lookup
  uses a 1024-byte stack buffer. `fun_config_init()` ignores the result of
  `fun_cli_parse_args()`, and `fun_cli_parse_args()` ignores `fun_hashmap_put()`.
- `fun_platform_env_lookup(const char *name, char *out_buf, size_t buf_size)`
  is an internal symbol defined in `arch/config/{linux,windows}-amd64/env.c`
  and forward-declared in `src/config/config.c` and both platform fallback
  tests. It returns `0` for success and `-1` for not found, so it cannot report
  a too-small buffer or a platform error.
- Linux `arch/config/linux-amd64/env.c` is freestanding (raw syscalls only, no
  libc): it scans `fun_arch_get_envp()` when set, otherwise reads at most
  64 KiB of `/proc/self/environ` into a single stack buffer. Windows falls back
  to `GetEnvironmentVariableA(name, out_buf, buf_size)` and treats
  `result >= buf_size` as not found.
- `include/fundamental/error/error.h` defines config codes 220-225; 226-229
  are free before `ERROR_CODE_NETWORK_INIT_FAILED` (230). Static error values
  follow the `ERROR_RESULT_<NAME>` pattern. `ERROR_RESULT_CONFIG_INVALID_APP_NAME`
  currently says "Invalid app name (null or empty)" and must cover overlong
  names too.
- `tests/config/test_config.c` stores mock environment strings in
  `static char env_storage[256][256]` through `fun_string_template(..., 256)`.
  Simply enlarging that destination is not enough:
  `fun_string_template()` copies each `${...}` string through its own fixed
  `char buffer[256]` (`src/string/stringTemplate.c`) and `fun_string_copy()`
  returns `ERROR_CODE_BUFFER_TOO_SMALL` for values of 256 bytes or more
  (`src/string/stringOperations.c`), and `set_mock_env()` ignores that result.
  Mock entries must be built manually (`snprintf`/`memcpy` into per-slot
  storage) for the long-value tests.
- `tests/config/build-linux-amd64.sh` already compiles
  `arch/config/linux-amd64/env.c` into the config binary and supports
  `CFLAGS_EXTRA=-fsanitize=address` with an instrumentation check. ASan with
  `ASAN_OPTIONS=detect_leaks=0` checks out-of-bounds accesses only; leak
  checking requires a separate run with `ASAN_OPTIONS=detect_leaks=1`.
- Many build scripts compile `arch/config/*/env.c` and `src/config/config.c`
  with only `-Iinclude`. New internal headers under `src/config/` must be
  included with relative paths from outside `src/config/` (see D1), and no new
  C source files may be added without editing all those scripts.
- Baseline `openspec/specs/config/spec.md` Constraints text says "Load
  operation always succeeds unless app_name is NULL or memory allocation fails".
  OpenSpec delta operations cannot modify Constraints; it is updated after the
  archive sync (see Migration Plan / tasks follow-up).

## Goals / Non-Goals

**Goals:**

- One ownership rule for all three maps: every stored key/value string is an
  exact-size `fun_memory_allocate()` copy owned by `Config` and freed by
  `fun_config_destroy()`.
- One internal platform environment contract covering found, not found,
  buffer-too-small with exact required size, and platform error, implemented
  consistently on Windows and Linux.
- Lossless environment lookup on both platforms for values up to platform
  environment limits and for Linux blocks of any size via bounded-memory
  streaming.
- Error propagation through every accessor and through `fun_config_init()`,
  with no fallback to INI on failure and no default substitution except on
  `ERROR_CODE_CONFIG_KEY_NOT_FOUND`.
- Deterministic, non-test-only internal seams so every spec scenario is
  exercised by a real test without injecting faults through `#ifdef`s.

**Non-Goals:**

- INI size/key/value/write bounds and INI write atomicity (unchanged).
- OS environment limits (Windows ~32 KiB block, Linux `ARG_MAX`): those are
  platform failures and are reported, not worked around.
- A generic error-code taxonomy revision outside the one new config code and
  the `INVALID_APP_NAME` message update.
- Thread safety of a `Config`; accessors/mutation remain single-threaded per
  instance.
- Pure out-of-memory simulation in the CLI parser or name builder: parser map
  errors and lookup sizing allocation failures have deterministic fault tests;
  ordinary allocation-error checks remain required implementation code.

## Decisions

### D1 - Internal headers, include conventions and platform lookup contract

New internal headers live under `src/config/` (no build-script changes; no new
`.c` files):

- `src/config/configPlatformEnv.h` (guard
  `LIBRARY_CONFIG_PLATFORM_ENV_H`, sole include `<stddef.h>` for `size_t`):

```c
typedef enum {
    FUN_PLATFORM_ENV_FOUND = 0,
    FUN_PLATFORM_ENV_NOT_FOUND = 1,
    FUN_PLATFORM_ENV_TOO_SMALL = 2,
    FUN_PLATFORM_ENV_ERROR = 3
} FunPlatformEnvStatus;

FunPlatformEnvStatus fun_platform_env_lookup(const char *name,
                                             char *out_buf, size_t buf_size,
                                             size_t *out_len);
```

- `src/config/configEnvLookup.h` (guards and same-directory includes; includes
  `<stdbool.h>`, `<stddef.h>`, `fundamental/error/error.h`,
  `fundamental/memory/memory.h`, `configPlatformEnv.h`): callback-driven
  sizing helper and name builder (D4).
- `src/config/configEnvStream.h` (`<stddef.h>`, `configPlatformEnv.h`):
  reader-callback stream parser declaration (D8).
- `src/config/configInternal.h` (`fundamental/config/config.h`,
  `configEnvLookup.h`): init ops seam (D6).
- `src/config/cliParser.h` (`fundamental/error/error.h`,
  `fundamental/hashmap/hashmap.h`): `fun_cli_parse_args()` declaration.

Relative include paths (existing build scripts pass only `-Iinclude`):

- `src/config/config.c` includes internal headers by basename
  (`#include "configPlatformEnv.h"`, `"configEnvLookup.h"`,
  `"configInternal.h"`, `"cliParser.h"`). Replace the old
  `fun_platform_env_lookup` forward declaration in `config.c` with
  `#include "configPlatformEnv.h"`.
- `arch/config/linux-amd64/env.c` and
  `arch/config/windows-amd64/env.c`:
  `#include "../../../src/config/configPlatformEnv.h"`; Linux also
  `#include "../../../src/config/configEnvStream.h"`.
- `tests/config/test_config.c`: relative includes for
  `../../src/config/configEnvLookup.h`, `configInternal.h`, `cliParser.h`
  (and existing `iniParser.h`).
- `tests/config/test_env_fallback_linux-amd64.c`: relative includes for
  `configPlatformEnv.h` and `configEnvStream.h`.
- `tests/config/test_env_fallback_windows-amd64.c`: relative include for
  `configPlatformEnv.h`.

Exact platform contract:

- Arguments: `name` non-NULL/non-empty, `out_buf` non-NULL, `buf_size > 0`,
  `out_len` non-NULL. Any violation returns `FUN_PLATFORM_ENV_ERROR` (setting
  `*out_len = 0` when `out_len` is non-NULL), before touching the environment.
- `FUN_PLATFORM_ENV_FOUND`: `out_buf` holds the NUL-terminated value;
  `*out_len` is the value length **excluding** the terminating NUL and is
  strictly `< buf_size`.
- `FUN_PLATFORM_ENV_NOT_FOUND`: `*out_len = 0`; `out_buf` untouched.
- `FUN_PLATFORM_ENV_TOO_SMALL`: `*out_len` is the required buffer size
  **including the terminating NUL** (`value_length + 1`, at least 1); writes no
  more than `buf_size` bytes to `out_buf` (prefix contents unspecified). Never
  returns `TOO_SMALL` with `*out_len <= buf_size`.
- `FUN_PLATFORM_ENV_ERROR`: platform open/read/query failure or invalid
  arguments; `*out_len = 0`. Distinct from `NOT_FOUND`.

Alternatives rejected: magic `int` return codes; platform allocation (mixes
allocator ownership into freestanding arch code); adding a new shared `.c`
file (would require editing every demo/test build script).

### D2 - Error code and error propagation model

In `include/fundamental/error/error.h`:

- Add after 225:

```c
#define ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED 226
static ErrorResult ERROR_RESULT_CONFIG_ENV_LOOKUP_FAILED = {
    ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED, "Environment variable lookup failed"
};
```

- Update `ERROR_RESULT_CONFIG_INVALID_APP_NAME` message to
  `"Invalid application name"` (empty, overlong or otherwise invalid).

Mapping:

- Platform status `ERROR` -> `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED` (226).
- Exhausted retry bound, invalid required size (0, `<= offered capacity`, or
  `SIZE_MAX`), or an unknown callback status -> 226.
- `fun_memory_allocate()` failures (temporary buffer, owned copies, key copy,
  transformed name) -> propagate the allocation error unchanged.
- `fun_hashmap_put` / `fun_hashmap_put_if_absent` errors -> propagate
  unchanged (`ERROR_CODE_HASHMAP_FULL`, `ERROR_CODE_HASHMAP_DESTROYED`, ...).
- Map lookup misses return hashmap `ERROR_CODE_KEY_NOT_FOUND` (201)
  internally; the cascade converts an all-source miss to
  `ERROR_RESULT_CONFIG_KEY_NOT_FOUND` (220) for public getters. Any other map
  lookup error propagates.

### D3 - Owned per-entry storage for CLI and environment maps

Remove `CONFIG_CLI_POOL_SIZE`, `CONFIG_ENV_POOL_SIZE`, and the `cli_pool`,
`cli_pool_used`, `env_pool`, `env_pool_used`, `cli_pool_valid`,
`env_pool_valid` fields from `Config`. Document that `Config` is opaque, its
layout changed, and callers must recompile.

All three maps store `char *` key and value slots pointing to exact-size
(`length + 1`) heap copies allocated with `fun_memory_allocate()`:

- Generalise `config_ini_entry_free()` into `config_string_entry_free()`. In
  `fun_config_destroy()`, for each valid `cli_map`, `ini_map`, `env_map` whose
  `key_size == sizeof(char *) && value_size == sizeof(char *)`, walk with that
  callback before `fun_hashmap_destroy()`; the callback frees both pointed
  strings with `fun_memory_free()`.
- Remove pool allocation/free from `fun_config_init()` and
  `fun_config_destroy()`.

CLI parser (`src/config/cliParser.c`, declared in `cliParser.h`):

```c
ErrorResult fun_cli_parse_args(int argc, const char **argv, HashMap *out_pairs);
```

- For each `--config:key=value`: parse key/value spans. If
  `val_len >= 2 && val_start[0] == '"' && val_start[val_len - 1] == '"'`, copy
  the inner `val_len - 2` bytes (matching existing `cli_strip_quotes`);
  otherwise copy all `val_len` bytes.
- Allocate key copy `key_len + 1` and value copy `effective_len + 1` with
  `fun_memory_allocate()`. Copy bytes, NUL-terminate. On key allocation failure
  return the error; on value allocation failure free key copy and return error.
- Insert with duplicate ownership cleanup:
  1. `fun_hashmap_get(out_pairs, &key_copy, &old_val)`.
  2. `OK` (duplicate): `fun_hashmap_put(out_pairs, &key_copy, &val_copy)`
     overwrites the existing value pointer slot and leaves the existing key.
     On success free `old_val` and free unused `key_copy`; on failure free
     `key_copy` and `val_copy`, return error.
  3. `ERROR_CODE_KEY_NOT_FOUND` (201): `fun_hashmap_put(...)`; on success the
     map owns both copies; on failure free both and return error.
  4. Any other error: free both and return it.
- Per-argument failures free that argument's new copies immediately. Earlier
  entries remain owned by `out_pairs`; `fun_config_init_with_ops()` calls
  `fun_config_destroy()` on failure, releasing them and zeroing the Config.
- Replace the ignored call site with
  `error = ops.cli_parse(argc, argv, &cfg->cli_map, ops.cli_context);` then
  `if (fun_error_is_error(error)) goto fail;`.

Direct deterministic test seam: call `fun_cli_parse_args(argc, argv, &zeroed_map)`
with a `--config:` argument; `fun_hashmap_get` returns
`ERROR_CODE_HASHMAP_DESTROYED` (205), the parser must return 205 and free the
allocated key/value copies (checked by LeakSanitizer).

Environment cache insertion (`config.c`): allocate exact `key_len + 1` key
copy, insert with `fun_hashmap_put_if_absent(&config->env_map, &key_copy,
&val_copy)`. On error or `inserted.value == false`, free both copies; if false
and an existing entry can be fetched via `fun_hashmap_get`, return it, else
return `ERROR_RESULT_CONFIG_ENV_LOOKUP_FAILED`. Success transfers ownership.

### D4 - Testable env lookup helper, retry bounds and full-length name builder

`src/config/configEnvLookup.h`:

```c
typedef FunPlatformEnvStatus (*FunConfigEnvLookupFn)(
    const char *name, char *out_buf, size_t buf_size, size_t *out_len,
    void *context);

typedef struct {
    FunConfigEnvLookupFn lookup;
    void *context;
} FunConfigEnvLookup;

/* Allocator callback used by the environment name builder and lookup seam. */
typedef MemoryResult (*FunConfigAllocFn)(size_t size, void *context);

ErrorResult fun_config_env_lookup_value(FunConfigEnvLookup lookup,
                                        const char *env_name,
                                        char **out_value, bool *out_found);

ErrorResult fun_config_env_lookup_value_with_alloc(
    FunConfigEnvLookup lookup, const char *env_name, char **out_value,
    bool *out_found, FunConfigAllocFn alloc, void *context);

ErrorResult fun_config_build_env_name(const char *app_name, const char *key,
                                      FunConfigAllocFn alloc, void *context,
                                      char **out_name);
```

`fun_config_env_lookup_value()` and
`fun_config_env_lookup_value_with_alloc()` are non-static in `config.c`
(production seams, not test-only `#ifdef`). `fun_config_env_lookup_value()`
is the production wrapper that delegates to
`fun_config_env_lookup_value_with_alloc(..., <adapter over
fun_memory_allocate>, NULL)` so production uses `fun_memory_allocate()`.
Deterministic tests call
`fun_config_env_lookup_value_with_alloc()` with an injected `FunConfigAllocFn`
and context to exercise allocation failure of the temporary retry buffer and
of the owned `FOUND` copy. The helpers are used for key lookups and
`FUNDAMENTAL_APP_NAME` identity lookups. `FunConfigEnvLookup` itself has only
`lookup` and `context` fields (no allocator fields).

Semantics: out-parameters are cleared **independently** before argument
validation and every early return: if `out_value` is non-NULL set
`*out_value = NULL`; if `out_found` is non-NULL set `*out_found = false`.
Then invalid arguments (`lookup.lookup == NULL`, `env_name == NULL`,
`out_value == NULL`, or `out_found == NULL`) return
`ERROR_RESULT_NULL_POINTER`; a non-NULL out-parameter is still cleared even
when the other pointer is NULL. On success, either `out_found == false` and
`*out_value == NULL` (callback `NOT_FOUND`) or `out_found == true` with an
owned exact-size copy.

Algorithm:

- Constants: `CONFIG_ENV_INITIAL_BUFFER 1024u`,
  `CONFIG_ENV_LOOKUP_MAX_ATTEMPTS 4u` (local to `config.c`).
- Attempt 1 uses `char stack_buf[1024]` (`capacity = 1024`).
- For up to 4 attempts call `lookup.lookup(env_name, buf, capacity, &len,
  lookup.context)`:
  - `FOUND`: validate `len < capacity && buf[len] == '\0'` (else free heap
    buffer, return 226). Allocate owned copy `len + 1` via the injected or
    default `fun_memory_allocate()` allocator, copy `len` bytes + NUL, free
    temporary heap buffer if any, return success/copy. Allocation failure frees
    the heap buffer(s) and returns the allocation error.
  - `NOT_FOUND`: free heap buffer if any, set `*out_found = false`, return
    `ERROR_RESULT_NO_ERROR`.
  - `TOO_SMALL` on the **final (4th) allowed attempt**: do NOT allocate or
    resize; free any heap buffer and return
    `ERROR_RESULT_CONFIG_ENV_LOOKUP_FAILED` (226), matching retry exhaustion
    (including when `len` is a seemingly allocatable size such as
    `SIZE_MAX - 1`). On attempts 1..3: concrete validation
    `len == 0 || len <= capacity || len > SIZE_MAX - 1` -> free heap buffer,
    return 226. Otherwise allocate `len` bytes via the injected or default
    allocator (production wrapper passes `fun_memory_allocate`) **before**
    freeing the previous heap buffer; if allocation fails, free the previous
    heap buffer and return the allocation error. On success free the previous heap buffer (never the stack
    buffer), set `buf = new_buffer`, `capacity = len`, continue. An allocation
    failure on attempts 1..3 (including `SIZE_MAX - 1` on attempt 1) therefore
    propagates the memory error as before. (`SIZE_MAX - 1` on attempt 1 is used
    to exercise that deterministic allocation-failure path.)
  - `ERROR`: free heap buffer, return `ERROR_RESULT_CONFIG_ENV_LOOKUP_FAILED`.
  - Any other status: free heap buffer, treat as `ERROR`.
- After 4 attempts still `TOO_SMALL`: free heap buffer, return 226.
- The temporary heap buffer (if allocated) is freed on every exit path:
  successful copy, malformed `FOUND` validation, invalid `TOO_SMALL`,
  allocation failure on any retry, `ERROR`/unknown status, and retry
  exhaustion. Deterministic tests cover first `TOO_SMALL` required 2048 (above
  the 1024 initial capacity) then `FOUND`, `TOO_SMALL` 2048 then `TOO_SMALL`
  `SIZE_MAX - 1` on attempt 2 (previous buffer freed on allocation failure),
  final-attempt `TOO_SMALL` with `SIZE_MAX - 1` (no allocation/resize attempted,
  returns 226, heap freed), malformed `FOUND` variants, unknown status,
  owned-copy allocation failure via
  `fun_config_env_lookup_value_with_alloc()`'s injected allocator, and heap
  cleanup after retry for `NOT_FOUND`/`ERROR`/malformed/invalid `TOO_SMALL`
  (verified by leak detection).

`fun_config_build_env_name()` is non-static in `config.c`; production passes an
allocator adapter returning `fun_memory_allocate(size)`. Compute
`app_len = strlen(app_name)`, `key_len = strlen(key)`, check overflow of
`app_len + 1 + key_len + 1` (return `ERROR_RESULT_INTEGER_OVERFLOW`), allocate
via `alloc(size, context)`; on allocation error set `*out_name = NULL` and
return that error. Fill sanitised uppercase app prefix, `'_'`, uppercase key
with `.`→`'_'`, NUL-terminate, set `*out_name`. No length cap. Caller frees
with `fun_memory_free()`.

Cascade `config_cascade_lookup(Config *config, const char *key,
const char **out_value)` returns `ErrorResult`, sets `*out_value = NULL`:

1. CLI: if `cli_map_valid`, hashmap get; `OK` returns value; 201 continues;
   other error returns it.
2. Environment: only if `env_map_valid && app_name_buf[0] != '\0'`.
   - Cache get: `OK` returns; 201 continues; other error returns it.
   - Build env name with `fun_config_build_env_name()` (production allocator);
     error propagates. Call `fun_config_env_lookup_value()` with production
     adapter; free env name in all paths. `out_found == false` continues to INI
     without caching a miss. Error propagates. Found: allocate key copy; if
     that allocation fails, free the owned value copy returned by the lookup
     helper and return the allocation error (never leak `val_copy`). Otherwise
     insert via `fun_hashmap_put_if_absent`; on error or duplicate, free
     `key_copy` and `val_copy` (returning any existing entry if retrievable),
     and on success return the cached value copy.
3. INI: if `ini_map_valid`, lookup; `OK` returns; 201 returns
   `ERROR_RESULT_CONFIG_KEY_NOT_FOUND`; other error returns it. If
   `ini_map_valid` is false, or CLI missed, the environment is unavailable/not
   found and INI missed or is absent, return
   `ERROR_RESULT_CONFIG_KEY_NOT_FOUND` (which public getters expose as
   `ERROR_CODE_CONFIG_KEY_NOT_FOUND` and `*_or_default()` substitutes).

Failure propagation tests use a forged `Config` with a valid empty CLI map, a
valid INI map containing the key, and `env_map_valid = true` with a zeroed
`env_map`; cache lookup returns `ERROR_CODE_HASHMAP_DESTROYED` (205) and must
propagate without consulting INI. The 226 mapping is tested directly on
`fun_config_env_lookup_value()` with `ERROR` and exhaustion callbacks, and on
`fun_config_init_with_ops()` identity lookup failures. Getter propagation
(205) and platform-failure mapping (226) are verified as these two logical
layers: getters propagate whatever `ErrorResult` the cascade returns, and the
cascade's environment step returns 226 when the lookup helper maps a platform
failure.

### D5 - Getter, `fun_config_has` and `*_or_default` error propagation

- `fun_config_get_string()`: lookup error -> `value = NULL`, `error =
  lookup_error`; success -> `value = looked-up value`.
- `fun_config_get_int()` / `fun_config_get_bool()`: lookup error propagated
  with value left at `0` / `false`; lookup success parses as before.
- `fun_config_has()`: lookup `OK` -> `value = true`, no error; lookup
  `ERROR_CODE_CONFIG_KEY_NOT_FOUND` (220) -> `value = false`, no error; any
  other lookup error -> `value = false`, `result.error = lookup_error`.
- `fun_config_get_*_or_default()`: keep the `if (result.error.code ==
  ERROR_CODE_CONFIG_KEY_NOT_FOUND)` replacement; every other error (env lookup
  failure, allocation, parse, null pointer) is returned unchanged with default
  ignored.
- Never consult INI after an environment lookup error; a CLI hit returns before
  any environment access.

### D6 - Identity bounds and init-ops seam

Effective app names validated before copy:

- Non-NULL, non-empty explicit `app_name` with `strlen >= CONFIG_APP_NAME_MAX`
  fails init with `ERROR_CODE_CONFIG_INVALID_APP_NAME`; length
  `CONFIG_APP_NAME_MAX - 1` (255) accepted.
- Identity resolution reads `FUNDAMENTAL_APP_NAME` through
  `fun_config_env_lookup_value(ops.env_lookup, "FUNDAMENTAL_APP_NAME", ...)`:
  - lookup or allocation error propagates out of initialization, except
    callback `NOT_FOUND` which falls back to argv;
  - empty value: free copy, fall back to argv (preserved);
  - non-empty length `>= CONFIG_APP_NAME_MAX`: free copy, return
    `ERROR_RESULT_CONFIG_INVALID_APP_NAME` (do not truncate, do not fall back);
  - otherwise copy, free temp, identity found.
- `config_identity_from_argv()` guard order: first reject
  `out == NULL || out_size == 0` with no identity/`ERROR_RESULT_NO_ERROR`
  without writing through `out`; only when `out` is valid and `out_size > 0`
  write `out[0] = '\0'`; then treat `arg0 == NULL`/empty or `out_size < 2` as
  no identity. Next locate the basename and strip a trailing `.exe` from the
  full basename before truncating anything (do not clamp to `out_size - 1`
  first); empty -> no identity; stripped length `>= CONFIG_APP_NAME_MAX` ->
  `ERROR_RESULT_CONFIG_INVALID_APP_NAME` (no truncation); otherwise copy the
  stripped name. A 255-byte basename followed by `.exe` (259 raw bytes) is
  therefore accepted with the 255-byte stripped name.
- Portable INI path limits (same rule on all platforms, no `#ifdef`/OS logic,
  defined as `CONFIG_INI_FILENAME_MAX 255` and `CONFIG_INI_PATH_MAX 260` in
  `config.h` beside the other INI bounds): treat the INI source as absent and
  skip INI loading and path capture when `filename_len = strlen(effective_name)
  + 4 > CONFIG_INI_FILENAME_MAX` (> 255 bytes for `{app_name}.ini`) **or** the
  **raw concatenated full path length** `raw_len = dir_len + sep + filename_len
  >= CONFIG_INI_PATH_MAX` (>= 260 bytes), where `dir_len = strlen(exe_dir)` is
  the raw executable-directory string returned by the platform helper (not a
  rendered `Path`), `sep = 0` when `dir_len > 0` and `exe_dir[dir_len - 1]` is
  `/` or `\` else `1`, and `filename_len = strlen(effective_name) + 4`.
  `raw_len` is computed **before** any `fun_path_from_cstr()`,
  `fun_path_join()`, `fun_path_to_string()` or path normalization; on Windows
  `Path` rendering can strip the `C:`/UNC prefix, so the rendered string can be
  shorter than this raw concatenation and MUST NOT be used for the limit. An
  empty `exe_dir` or unsafe single-component violation also skips. When
  skipped: initialization still succeeds, the full app name is used for
  environment-prefix lookups, `ini_path_valid` remains false, `ini_path_buf[0]`
  stays `'\0'`, no open is attempted, and `fun_config_set_ini()` reports
  `ERROR_CODE_CONFIG_INI_NOT_FOUND`; init never returns
  `ERROR_CODE_PATH_TOO_LONG` or `ERROR_CODE_FILE_IO_FAILED` for this case. This
  covers both long filename components (252-255-byte names) and accepted names
  in deep directories whose raw concatenated path reaches 260 bytes on Windows
  MAX_PATH or the uniform portable limit; normal short names below both limits
  load INI normally. The previous `app_len + 4 < CONFIG_PATH_MAX` branch is
  replaced by this explicit check. Update the old 519-char app-name test to
  expect overlong rejection; path-safety coverage stays in
  `test_config_set_ini_rejects_path_app_name`.

`src/config/configInternal.h`:

```c
typedef bool (*FunConfigExeDirFn)(char *out_dir, size_t buf_size,
                                  void *context);

typedef ErrorResult (*FunConfigCliParseFn)(int argc, const char **argv,
                                           HashMap *out_pairs, void *context);

typedef struct {
    FunConfigEnvLookup env_lookup; /* callback + context */
    FunConfigCliParseFn cli_parse;
    void *cli_context;
    FunConfigExeDirFn get_exe_dir; /* optional; NULL -> production helper */
    void *exe_dir_context;
} FunConfigInitOps;

AsyncResult fun_config_init_with_ops(Config *config, String app_name,
                                     int argc, const char **argv,
                                     FunConfigInitOps ops);
```

`FunConfigExeDirFn` returns true and writes a NUL-terminated directory into
`out_dir` (bounded by `buf_size`) or false when unavailable, mirroring
`fun_platform_get_executable_dir() == 0`. If `ops.get_exe_dir` is NULL,
`fun_config_init_with_ops()` uses a production adapter over
`fun_platform_get_executable_dir()`; tests inject synthetic deep/near-limit
directories deterministically to exercise the 255/260 raw-path rule
without depending on checkout path length or creating >MAX_PATH fixtures.

- `fun_config_init_with_ops()` contains the body of `fun_config_init()`. It
  uses `ops.env_lookup` for `FUNDAMENTAL_APP_NAME` and
  `ops.cli_parse(argc, argv, &cfg->cli_map, ops.cli_context)` for CLI parsing
  (when `argc > 0 && argv`); if `ops.cli_parse == NULL` while CLI args exist,
  return `ERROR_RESULT_NULL_POINTER`. Failures take the existing `fail:` path
  (`fun_config_destroy(config); *config = (Config){ 0 };`).
- Public `fun_config_init()` builds production ops with an env adapter calling
  `fun_platform_env_lookup` (context NULL) and a CLI adapter calling
  `fun_cli_parse_args(argc, argv, out_pairs)` (ignoring context), then
  delegates.
- A failing injected `cli_parse` may insert owned key/value copies into
  `out_pairs` before returning an error; the `fail:` path's
  `fun_config_destroy()` frees those entries too, which the ASan leak check
  verifies. Every test calling `fun_config_init_with_ops()` with `argc > 0` and
  non-NULL `argv` must pass a non-NULL `ops.cli_parse` (a no-op callback
  returning `ERROR_RESULT_NO_ERROR` unless testing CLI failure), otherwise the
  seam returns `ERROR_RESULT_NULL_POINTER` as specified above.
- This seam makes identity lookup failure/exhaustion/allocation failure and
  CLI parser error propagation deterministically testable without altering
  public behavior.

### D7 - Windows environment lookup (`arch/config/windows-amd64/env.c`)

Implement D1. Validate arguments per D1 first, before any environment access
including the mock branch (all four invalid cases return `ERROR`, setting
`*out_len = 0` when non-NULL). Then keep the test-only
`fun_arch_get_envp()` branch next: exact `name` followed by `'='`; compute
value length; if `len + 1 > buf_size` set `*out_len = len + 1`, return
`TOO_SMALL`; else copy `len` bytes + NUL, `*out_len = len`, return `FOUND`;
absent `NOT_FOUND`, `*out_len = 0`.

Real path (when no mock envp is set):

1. `SetLastError(ERROR_SUCCESS); DWORD needed = GetEnvironmentVariableA(name, NULL, 0);`
   (required bytes including NUL; empty returns 1; absent returns 0 with
   `ERROR_ENVVAR_NOT_FOUND` (203)).
2. Classify:
   - `needed == 0` and last error `ERROR_ENVVAR_NOT_FOUND` -> `NOT_FOUND`,
     `*out_len = 0`.
   - `needed == 0` and last error `ERROR_SUCCESS` -> present empty value
     (legacy): since `buf_size > 0` was validated, set `out_buf[0] = '\0'`,
     `*out_len = 0`, return `FOUND` (no dead `else`/`TOO_SMALL` branch).
   - `needed == 0` other last error -> `ERROR`.
   - `needed == 1` -> present empty value: set `out_buf[0] = '\0'`,
     `*out_len = 0`, return `FOUND` without a second call and with no dead
     `else`/`TOO_SMALL` branch.
   - `needed > 1`: if `(size_t)needed > buf_size`, `*out_len = needed`,
     `TOO_SMALL` (so `*out_len > buf_size` always). Otherwise copy.
3. Capacity handling: `DWORD capacity = buf_size > (size_t)0xFFFFFFFFu ?
   (DWORD)0xFFFFFFFFu : (DWORD)buf_size;`. Since the `TOO_SMALL` check above
   ensures `buf_size >= needed` and `needed` is a `DWORD`, `capacity >= needed`.
   Call `SetLastError(ERROR_SUCCESS); DWORD got =
   GetEnvironmentVariableA(name, out_buf, capacity);`.
   - `got == 0`: last error `ERROR_ENVVAR_NOT_FOUND` -> `NOT_FOUND`;
     `ERROR_SUCCESS` -> became empty: set `out_buf[0] = '\0'`, `*out_len = 0`,
     return `FOUND` (no dead `else`/`TOO_SMALL` branch since `buf_size > 0`);
     else `ERROR`.
   - `got >= capacity`: value grew between query and copy. Return `TOO_SMALL`
     with `*out_len = (size_t)got` **only if** `(size_t)got > buf_size`;
     otherwise return `ERROR` (ensures `TOO_SMALL` never carries `*out_len <=
     buf_size`, including the `buf_size > UINT32_MAX` clamp case).
   - `got < capacity`: ensure `out_buf[got] = '\0'`, `*out_len = got`,
     `FOUND` (length excludes NUL).

No impossible "needed outside DWORD range" case; `needed` is `DWORD` by type.

### D8 - Linux environment lookup, stream parser seam and raw-syscall fallback

`src/config/configEnvStream.h`:

```c
typedef long (*FunConfigEnvReadFn)(void *context, char *buffer, size_t size);

FunPlatformEnvStatus fun_config_env_stream_lookup(
    const char *name, FunConfigEnvReadFn read_fn, void *reader_context,
    char *out_buf, size_t buf_size, size_t *out_len);
```

Reader contract: returns `> 0` bytes read, `0` EOF, `< 0` reader failure. The
parser is implemented non-static in `arch/config/linux-amd64/env.c` (no libc,
no syscalls) and production's fallback uses it with a raw-syscall reader
callback. It validates D1 arguments plus `read_fn != NULL` (invalid ->
`FUN_PLATFORM_ENV_ERROR`, `*out_len = 0` when non-NULL).

`envp` vector branch: exact match scan, compute value length, `TOO_SMALL` with
`len + 1` if it does not fit, else copy; absent `NOT_FOUND`.

`/proc/self/environ` fallback:

- Remove `ENV_FALLBACK_CAPACITY`, `read_environ_block()` and
  `lookup_in_env_buffer()`. Define `#define ENV_FALLBACK_CHUNK_SIZE 4096`.
- Open `/proc/self/environ` with `syscall2(SYS_open, ..., O_RDONLY)`; `fd < 0`
  maps to `FUN_PLATFORM_ENV_ERROR` (not `NOT_FOUND`), with `*out_len = 0`.
  Callback context is the file descriptor (e.g. cast through
  `long`/`intptr_t`): reader callback returns
  `syscall3(SYS_read, fd, (long)buffer, (long)size)`. Close with
  `syscall1(SYS_close, fd)` on every exit path (ignore close result). Any
  open or reader failure returns `FUN_PLATFORM_ENV_ERROR` before a complete
  match is produced. Reader-callback tests cover read failures (immediate `-1`
  and data-then-`-1`); the `fd < 0` open-failure branch is covered by code
  inspection/unit review rather than an injected open seam.
- Stream parser loop reads via `read_fn(reader_context, chunk,
  ENV_FALLBACK_CHUNK_SIZE)`; `n < 0` -> ERROR; `n == 0` -> EOF; processes bytes
  (`chunk` need not be NUL-terminated) with persistent state across chunks:
  - States: `ENTRY_START`, `MATCH_NAME`, `EXPECT_EQUAL`, `SKIP_ENTRY`,
    `IN_VALUE`; persistent `match_index`, `value_len`.
  - `ENTRY_START`: `'\0'` stays; byte equal `name[0]` starts matching
    (`match_index = 1`; if `name_len == 1` -> `EXPECT_EQUAL`, else
    `MATCH_NAME`); other byte -> `SKIP_ENTRY`.
  - `MATCH_NAME`: matching `name[match_index]` advances; reaching `name_len`
    -> `EXPECT_EQUAL`; `'\0'` -> `ENTRY_START`; mismatch -> `SKIP_ENTRY`.
  - `EXPECT_EQUAL`: `'='` -> `IN_VALUE` with `value_len = 0`; `'\0'` ->
    `ENTRY_START`; otherwise -> `SKIP_ENTRY`.
  - `SKIP_ENTRY`: `'\0'` -> `ENTRY_START`, otherwise stays.
  - `IN_VALUE`: `'\0'` marks value complete and stops reading; other byte
    increments `value_len`, writing to `out_buf[value_len - 1]` only while
    `value_len <= buf_size - 1`. Longer values keep counting to their
    terminating NUL to compute exact required size without overrunning
    `out_buf`.
  - EOF while `IN_VALUE` also treats value as complete (defensive for a block
    without final NUL); EOF in other states -> `NOT_FOUND`.
- Result: value completed and `value_len < buf_size` -> `out_buf[value_len] =
  '\0'`, `*out_len = value_len`, `FOUND`; else `*out_len = value_len + 1`,
  `TOO_SMALL` (guard `value_len == SIZE_MAX` -> ERROR). No match -> `*out_len =
  0`, `NOT_FOUND`.
- Byte-wise transitions persist across chunk calls, so splitting a name, `=`,
  value or terminator across a 4096-byte chunk boundary has no special case.
  Tests feed fake readers in exact 4096-byte chunks (and partial/chunked
  readers) with entries positioned across the boundary, plus failing/partial
  readers to verify ERROR mapping.

### D9 - Documentation and stale baseline Constraints

Update `include/fundamental/config/config.h`:

- Remove `CONFIG_CLI_POOL_SIZE` / `CONFIG_ENV_POOL_SIZE` and pool fields;
  document opaque layout/recompile requirement.
- Document lossless CLI/environment values (no 1024-byte env truncation, no
  64 KiB Linux fallback cap, values up to platform env limits), app-name bound
  (`< CONFIG_APP_NAME_MAX`, otherwise `ERROR_CODE_CONFIG_INVALID_APP_NAME`);
  accepted app names whose `{app_name}.ini` component exceeds 255 bytes or
  whose raw concatenated full INI path length (raw `exe_dir` string + one
  separator when `exe_dir` does not end in `/` or `\` + `{app_name}.ini`
  filename, computed before `Path` parsing/rendering/normalization) is at least
  260 bytes skip INI loading/path capture (portable rule on all platforms;
  `ini_path_valid` false, path buffer empty) and make `fun_config_set_ini()`
  return `ERROR_CODE_CONFIG_INI_NOT_FOUND`; full-length transformed env names;
  and `fun_config_init` error propagation for identity lookup/allocation and
  CLI parser errors. Document the new `CONFIG_INI_FILENAME_MAX` (255) and
  `CONFIG_INI_PATH_MAX` (260) bounds beside the other INI constants, including
  that the path limit uses the raw concatenation before `Path` rendering
  (Windows `Path` rendering may strip drive/UNC prefixes).
- Update getter/has/or_default error lists including
  `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED` and memory/map errors; defaults only
  for `KEY_NOT_FOUND`.
- Replace the stale `fun_config_set_ini()` paragraph claiming silent
  1024-byte/64 KiB truncation with lossless behavior (INI entry/rewrite bounds
  remain).

Update `.opencode/skills/fundamental-config.md`: document app-name bound
`< CONFIG_APP_NAME_MAX` -> `ERROR_CODE_CONFIG_INVALID_APP_NAME`, the portable
INI path limits (filename component >255 bytes or raw concatenated full path
`strlen(exe_dir) + separator + strlen(app_name) + 4` >=260 bytes, computed
before `Path` parsing/rendering, skips INI loading/path capture and yields
`ERROR_CODE_CONFIG_INI_NOT_FOUND` from `fun_config_set_ini()`), lossless env
lookup up to platform limits, environment lookup errors propagating from
getters/`fun_config_has`, and `*_or_default` defaulting only on
`KEY_NOT_FOUND`.

The baseline Constraints line in `openspec/specs/config/spec.md`, "Load
operation always succeeds unless app_name is NULL or memory allocation fails",
is stale (empty/overlong app names, INI read failures, env identity lookup
failures and CLI parse errors already fail initialization). OpenSpec deltas
cannot modify Constraints, so this is a post-archive edit (not
delta-modifiable; see Migration Plan and the tasks Workflow follow-up): after
archive sync replace that line with "Load succeeds unless the app name is
invalid, a source fails (INI read, env identity lookup, CLI parse), or memory
allocation fails."

## Risks / Trade-offs

- **Linux streaming state-machine bug across chunk boundaries** -> byte-wise
  transitions with persistent state; deterministic stream-parser tests split
  name, `=`, value and terminator at 4096-byte boundaries plus 1-byte/chunked
  readers; real `/proc` child blocks >64 KiB and ASan OOB run.
- **Environment mutates between size query and copy** -> bounded 4-attempt
  sizing with validation; deterministic callback tests cover
  TOO_SMALL-then-FOUND, exhaustion (226), ERROR (226), invalid required sizes
  (226), and allocation failure propagation.
- **Mock environment helper trap** -> `fun_string_template` internally caps
  `${...}` strings at 256 bytes; mock entries are assembled manually in
  enlarged per-slot storage, and index/count state is reset per test.
- **Ownership leaks/double frees in CLI duplicate override or async env cache**
  -> explicit free order in D3; all copies freed by destroy; deterministic
  duplicate/destroy tests plus a separate ASan leak-detection run
  (`ASAN_OPTIONS=detect_leaks=1`) with expected zero leaks. If unrelated
  pre-existing leaks appear, isolate/document them and keep the new config
  ownership tests leak-free.
- **Pure OOM paths in parser/name builder are not deterministically inducible**
  -> parser map-error path and lookup sizing allocation failure have real
  fault-callback/destroyed-map tests; ordinary allocation checks remain
  required implementation code and are reviewed. The name builder has an
  injected allocator failure test.
- **Public header breaking changes (removed macros/fields, new error code)** ->
  documented; recompile callers; vendor/smoke-test `fundamental-cli` before
  push per `AGENTS.md`.
- **Windows API sizing edge cases** -> explicit classification in D7 and tests
  for invalid args, empty, absent, too-small, exact-fit, long values.
- **Overlong app names now rejected instead of truncated** -> documented and
  tested; existing 519-char test updated to assert rejection; path-safety
  coverage retained elsewhere.
- **Historical scenario names under MODIFIED** -> OpenSpec `--strict` requires
  MODIFIED blocks to retain baseline scenario names; the two "Known deviation"
  names are historical labels whose clauses now assert matching cross-platform
  behavior, while detailed behavior lives in the dedicated additive
  requirements.

## Migration Plan

No data migration. Callers recompile against updated headers (new error code,
removed pool macros/fields; `Config` remains caller-owned and opaque). Public
API call graph is unchanged. Rollback is a normal revert. On archive, the CLI
syncs the config spec delta; update the stale baseline Constraints line as
noted in D9 in the same follow-up commit and rerun `openspec validate --specs`.

## Open Questions

None.
