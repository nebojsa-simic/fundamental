# Design

## Context

See `proposal.md` — Why. Constraints that shape the approach:

- `file` and `stream` are already landed (slices 4a/4b): `fun_file_open`
  (`FUN_FILE_READ`, no `FUN_FILE_FOLLOW_LINKS` preserves today's O_NOFOLLOW /
  non-regular refusal), `fun_file_read_whole`, `fun_file_write_at`,
  `fun_file_close`, and `fun_stream_from_file` / `fun_stream_read`. Positioned
  I/O and ring/mmap strategies are measured results (root `AGENTS.md`), not to be
  re-derived; the config read path must build on the handle API, not `pread`/
  `ReadFile`/`stat`/`lseek` probes.
- `fun_ini_parse()` (`src/config/iniParser.c`) is destructive and last-wins
  (`fun_hashmap_put`); it trims and strips quotes. `fun_ini_set_line()` is the
  retained write-path transform and must stay byte-for-byte compatible with it.
- The entry points already hold argv: `arch/startup/linux-amd64/linux.c`
  `_start_c` reads `*sp` into `argc`/`argv`; `arch/startup/windows-amd64/
  windows.c` `mainCRTStartup` parses the command line into `g_argc`/`g_argv`.
- Config sources are compiled into `-nostdlib -ffreestanding` demos, so the load
  path must not reach libc (no `stat`/`lseek`/`errno`), and per-entry copies go
  through `fun_memory_allocate`.
- `ERROR_CODE_CONFIG_*` currently ends at `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
  (224); the next free slot is 225.

## Goals / Non-Goals

**Goals:**

- Caller-owned, async-initialised `Config` with `fun_config_init` and a
  pointer-returning `fun_config_get_global`.
- Resolve application identity so startup loads the right INI and environment
  prefix without a hard-coded name.
- Uncapped eager INI loading over the handle/stream APIs with per-entry bounds,
  first-wins duplicates, and an incremental lexer that is byte-boundary safe.
- A dedicated `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE` for the retained 64 KiB
  set_ini rewrite cap.

**Non-Goals:**

- Slice 6 streaming/atomic writer and Slice 7 lazy INI; GGUF private mmap; Path
  capacity redesign; benchmark harness; the recorded tidy-up list.
- Any change to `file`/`stream` (already landed).
- Refreshing the in-memory snapshot after a write (unchanged).

## Decisions

### D1 — `Config` is caller-owned and async-initialised

`fun_config_init(Config *, String app_name, int argc, const char **argv)` returns
`AsyncResult`. The `Config` is zero-initialised on entry, so accessors on a
partially failed init never read stack garbage; the caller destroys it with
`fun_config_destroy`. Byte counts (INI bytes read) flow through caller
out-parameters, not the result type, per the async pattern in root `AGENTS.md`.

- Alternatives: return a `ConfigResult` by value (kept the old ownership model and
  a copied struct); a synchronous init (blocks the async pipeline the module now
  lives in).
- Rationale: matches the landed async/file layers, removes the by-value copy
  hazard (config maps/pools are now single-owner), and removes `fun_config_load`
  and `DEFINE_RESULT_TYPE(Config)` outright.

### D2 — Identity is resolved only when `app_name` is NULL

Resolution order: `FUNDAMENTAL_APP_NAME`, else `basename(argv[0])` (directory and
`.exe` stripped), else no identity. A non-NULL non-empty `app_name` is used
directly (today's behaviour); empty is `ERROR_CODE_CONFIG_INVALID_APP_NAME`; NULL
triggers resolution. "No identity" means no INI path, no environment prefix, and
`--config:` only.

- Alternatives: derive basename before env (env should win — it is the explicit
  override `fun build` sets from `fun.ini`); always reject NULL (loses the
  implicit case that every entry point now needs).
- Rationale: matches the settled order; `argv[0]` is available because init is
  called from Phase 4 with the entry point's argv.

### D3 — Sanitise the app-name prefix in `config_build_env_name`

Every app-name character not in `[A-Za-z0-9]` becomes `_`, then the whole prefix
is uppercased; keys keep the existing dot→underscore + uppercase transform. The
`_` separator between prefix and key is unchanged.

- Alternatives: sanitise only `-`; sanitise the key too (would change existing
  key lookups).
- Rationale: a binary like `fundamental-cli` must yield a valid, stable
  `FUNDAMENTAL_CLI_` prefix without coupling to the key transform.

### D4 — Uncapped eager INI load via the handle/stream APIs

Open with `fun_file_open` (`FUN_FILE_READ`, no follow-links), wrap with
`fun_stream_from_file`, drain with `fun_stream_read` into a bounded read buffer
in a loop, then `fun_file_close`. No `stat`, no `lseek` size probe, no
`bytes_read != file_size` re-check. A missing file is not an error and yields
zero pairs; an open or read failure (permission, ring refusal) is reported as an
initialization failure. Each key/value is copied into an exact-sized
`fun_memory_allocate` (no sharing with a parse buffer), and duplicates use
`fun_hashmap_put_if_absent` so the first value silently wins (no log/warning/
callback).

- Alternatives: keep the whole-buffer flat read (re-caps at 64 KiB and needs a
  pre-read size with a at-probe failure mode); a `stat`+`lseek` size check (the
  summary forbids it; it reintroduces the probe/race the handle API removes).
- Rationale: the handle/stream APIs are the measured read path; eager, uncapped
  loading for a manifest-sized file is cheap, and first-wins via `put_if_absent`
  becomes settleable and testable.

### D5 — Entry bounds

`CONFIG_INI_KEY_MAX` = 256, `CONFIG_INI_VALUE_MAX` = 2048,
`CONFIG_INI_LINE_MAX` = key + value + `=` + CRLF + 64 bytes slack,
`CONFIG_INI_MAX_BYTES` = 2 MiB (bounds total parsed bytes). An overlong key or
value causes the whole line to be ignored, not truncated.

- Rationale: per-entry exact allocations need a bound; a key past 2 MiB is
  unreachable until the bound is raised (documented).

### D6 — Incremental lexer with a carry buffer

Replace the whole-buffer read path with `ini_lexer_next(&lexer, &key, &value)`
carrying `CONFIG_INI_LINE_MAX` bytes across chunk boundaries. It SHALL produce
identical results to the old parse at every byte split, including a `\r\n`
split across chunks; comment (`;`/`#`), blank and malformed lines are skipped.
`fun_ini_set_line` (write path) is retained unchanged.

- Alternatives: buffer the whole file then parse (that is the superseded path);
  a line lexer without a carry buffer (a split `\r\n` becomes a stray `\r` that
  corrupts the key/value).
- Rationale: streamed reads arrive in arbitrary chunks; parity at every boundary
  is the correctness criterion, and the write path is untouched.

### D7 — `set_ini` moves to the handle API with a dedicated cap error

`fun_config_set_ini` opens with `fun_file_open` (`FUN_FILE_WRITE |
FUN_FILE_REQUIRE_EXISTING`, no follow-links), reads the file back
(`fun_file_read_whole` into a 64 KiB buffer), applies `fun_ini_set_line`, writes
with `fun_file_write_at`, closes. Oversize file or result reports
`ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE` (225), distinct from
`ERROR_CODE_BUFFER_TOO_SMALL`. The preserved semantics otherwise hold unchanged
(byte preservation, last-occurrence rewrite, link/non-regular/missing refusal,
no fsync, partial-write caveat).

- Alternatives: continue using `fun_platform_*` text helpers only for set_ini
  (keeps two write paths); reuse `BUFFER_TOO_SMALL` (loses the distinct "the
  64 KiB rewrite cap specifically" signal the deferred streaming writer will
  substitute for).
- Rationale: one file write path on the handle API; the new code is the
  placeholder the streaming/atomic writer (Slice 6) will replace.

### D8 — Global access becomes a pointer

`fun_config_get_global(void)` returns `Config *`, NULL until Phase 4 init; the
global is `g_config`. Callers that copied the struct (`src/tls/tls_roots.c`,
`src/network/network.c`) take the pointer and NULL-guard. This is a breaking
change from the by-value copy.

- Alternatives: keep the copy (dangles once maps/pools are freed by destroy, and
  encourages misuse of `fun_config_destroy` on the copy).
- Rationale: a pointer is the honest contract for single-owner shared state
  freed at shutdown.

### D9 — Startup is wired through a weak link, `__main` is kept

`fun_startup_run(int argc, const char **argv)` is invoked two ways, so a binary
gets implicit startup only when it links `src/startup/startup.c`:

- The freestanding entry points (`_start_c` in linux.c, `mainCRTStartup` in
  windows.c) declare `extern void fun_startup_run(int, const char **)
  __attribute__((weak));` and call it through a `if (fun_startup_run)` guard
  with `(argc, argv)` just before `cli_main(argc, argv)`. A binary that does not
  link startup.c sees the weak reference as NULL and skips the call, leaving it
  entirely unaffected.
- `__main()` in `src/startup/startup.c` is **kept** so hosted consumers retain
  auto-startup; it now calls `fun_startup_run(0, NULL)` (it has no argv). With
  `argc == 0 && argv == NULL`, identity resolution skips the no-argv basename
  step and falls through `FUNDAMENTAL_APP_NAME` → "no identity", i.e. no INI, no
  environment prefix, `--config:` only.

Phase 4 calls `fun_config_init(&g_config, NULL, argc, argv)` and keeps config
failure non-fatal.

- Alternatives: remove `__main` entirely (breaks hosted auto-startup and forces
  every consumer to thread argv); a strong entry-point call (every freestanding
  binary would need the symbol, breaking binaries that intentionally omit
  startup).
- Rationale: the weak link makes startup opt-in by linking, and `__main` keeps
  hosted auto-startup with a well-defined no-argv identity fallback.

Verification (spike): the `extern void fun_startup_run(int, const char **)
__attribute__((weak)); if (fun_startup_run) ...` pattern was verified on MinGW
UCRT GCC 16.2 — an undefined weak symbol resolves to NULL and is skipped,
including under `-nostdlib -ffreestanding`, and resolves to the strong definition
when `src/startup/startup.c` is linked. No design change; the NULL-guard approach
stands.

## Risks / Trade-offs

- **Reader first-wins vs set_ini last-occurrence rewrite** → after this change a
  later duplicate is rewritten by `set_ini` but the reader returns the first
  duplicate; this is the retained write-path contract, unchanged here and
  expected to be reconciled by the streaming/atomic writer (Slice 6).
- **The handle/stream read has no fallback** → if the platform ring is refused
  (Docker seccomp, pre-22000 Windows), the open fails with the platform error;
  config init then reports failure (kept non-fatal at startup, accessors see
  defaults). This is the file layer's deliberate no-fallback contract.
- **`CONFIG_INI_MAX_BYTES` is a hard 2 MiB cap** → a key whose text begins past
  2 MiB is unreachable until the cap is raised; documented, not user-visible for
  manifest files.
- **`fun_config_get_global` returning NULL before init** → every caller needs a
  NULL guard; the two library callers are migrated in this change.
- **`demos/shutdown/demo.c` drops its explicit `fun_startup_run()` call** — startup
  is now implicit via the weak link (that demo links startup.c). Its `cli_main`
  still registers the cleanup handler, but that registration now happens *after*
  the signal handlers were installed by the entry-point startup, so the registered
  cleanup will not fire on Ctrl+C in this demo. This is a documented ordering
  consequence of implicit startup, not a blocker.
- **`__main()` is kept, calling `fun_startup_run(0, NULL)`** → hosted consumers
  retain auto-startup, but with no argv the config phase cannot see `--config:`
  arguments or derive a basename identity; it falls through to `FUNDAMENTAL_APP_NAME`
  then "no identity". Hosted programs that need full CLI/config should call
  `fun_startup_run(argc, argv)` themselves before `main` work begins.

## Migration Plan

Implement and build in this order: error code → header contract → identity +
env-name + eager load + lexer in `src/config/*` → global pointer + callers →
startup signature + entry points → set_ini handle migration → demo/test migration
→ Linux/freestanding checks. Each group lands its own tests (see `tasks.md`).
Rollback is a normal revert; the change compiles the migrated call sites
atomically so there is no intermediate broken tree at each commit.