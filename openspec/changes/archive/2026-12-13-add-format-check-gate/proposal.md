# Proposal

## Why

GitHub issue #29
(https://github.com/nebojsa-simic/fundamental/issues/29) reported that
`code-format.bat` - and its `.sh` twin - rewrites every `.c`/`.h` file in the
checkout with `clang-format -i` and offers no check mode. The tree is not
format-clean today (24 of 351 tracked files would change), so the documented
lint step mixes up to 24 unrelated formatting diffs into whatever change is in
progress, and CI cannot use the script as a pass/fail gate. Both scripts also
walk the worktree (`for /r`, `find .`) instead of the Git index, so untracked
or vendored trees are rewritten too.

Reproduced on `main` (be77a9f) with `clang-format 22.1.8`: running
`git ls-files "*.c" "*.h" | clang-format --dry-run --Werror -style=file`
reports exactly the 24 files the issue lists.

## What Changes

- `code-format.bat` and `code-format.sh` format only tracked sources
  (`git ls-files -- '*.c' '*.h'`), anchored to the repository root instead of
  the caller's working directory, so untracked and vendored files are never
  touched.
- New `check-format.bat` and `check-format.sh` run
  `clang-format --dry-run --Werror -style=file` over the same tracked file
  list, name every file that needs formatting, and exit non-zero when any file
  does. A clean tree exits 0, and a checkout with no tracked sources fails
  instead of silently passing. Index data is treated as untrusted input:
  options are terminated with `--`, Windows reads the list without C-quoting
  and without delayed expansion, and a tracked file missing from the worktree
  is reported as missing rather than as a formatting violation.
- The 24 files named in the issue are reformatted in one dedicated commit so
  the check mode starts green. All 24 diffs in that commit are whitespace-only
  (line joining, comment alignment, trailing blank lines); token streams are
  byte-identical to HEAD.
- `AGENTS.md` documents the check command next to the existing
  `code-format` entry and states that `code-format` only rewrites tracked
  files.
- `scripts/generate-root-certs.c` documents that a regenerated
  `src/crypto/tls_root_certs.c` must be formatted before it is committed, so
  regeneration cannot silently reintroduce a format failure. That four-line
  comment lands in the follow-up gate commit, not in the whitespace-only
  reformat commit.

## Capabilities

### New Capabilities

- `format-gate`: the contract for the repository's clang-format tooling - which
  files it may touch, what the check mode reports, and the exit status callers
  (developers, agents, CI) may rely on.

### Modified Capabilities

None. Formatting the tree and adding a gate changes tooling, not library or
test behavior, so no existing requirement changes.

## Impact

- `code-format.bat`, `code-format.sh`, new `check-format.bat` and
  `check-format.sh`, `AGENTS.md`, a comment in
  `scripts/generate-root-certs.c`.
- 24 reformatted sources across `arch/`, `demos/`, `include/`, `scripts/`,
  `src/` and `tests/`; whitespace only.
- No library source semantics, public API, test behavior, or build scripts
  change. `check-build-scripts.sh` keeps its scope (`tests/*/build-*` only) and
  is unaffected.
- Developer workflow: `code-format` is now safe to run at any time (it can
  only rewrite tracked files), and `check-format` is the non-destructive
  equivalent a commit hook or CI job can call.