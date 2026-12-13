# Tasks

## 1. Format baseline

- [x] 1.1 Reformat exactly the 24 files the issue lists with
  `clang-format -i -style=file`. Verify that every tracked `.c`/`.h` file
  passes `clang-format --dry-run --Werror -style=file`, and that the
  whitespace-stripped token stream (`git show HEAD:<file> | tr -d ' \t\r\n'`
  vs `tr -d ' \t\r\n' < <file>`) is byte-identical to HEAD for the 23 files
  whose only change is layout; `scripts/generate-root-certs.c` is verified the
  same way at the reformat commit, because task 1.2 adds a comment to it
  afterwards. At that step `git status --short` lists exactly those 24 paths
- [x] 1.2 Document in the header comment of `scripts/generate-root-certs.c`
  that the emitted `src/crypto/tls_root_certs.c` must be passed through
  `clang-format -i -style=file` before it is committed. Verify by reading the
  comment back and running `clang-format --dry-run --Werror -style=file
  scripts/generate-root-certs.c` (exit 0)

## 2. Formatting and check scripts

- [x] 2.1 Rewrite `code-format.sh` to select `git ls-files -- '*.c' '*.h'`,
  anchor at the script's own directory, format one file per invocation and
  exit non-zero if `clang-format` is missing or a file fails. Verify: create
  an untracked `scratch_probe.c` with bad formatting plus an untracked
  `probe_dir/x.h`, run the script from a subdirectory, and confirm both are
  byte-identical afterwards while a deliberately mis-formatted tracked file is
  reformatted; then delete the probes
- [x] 2.2 Add `check-format.sh` that dry-runs the same file list, prints
  `Not clang-format clean: <path>` for every unclean file, prints the
  `<unclean> of <total> files need clang-format` summary, and exits 1 when any
  file is unclean; exit 0 with `Format check passed (<total> files)` on a
  clean tree. Verify: exit 0 on the formatted tree, exit 1 listing the path
  after mis-formatting one tracked file (and the file is unchanged afterwards),
  exit 1 with a diagnostic when run from a copy inside an empty temporary Git
  repository, and, with temporary tracked probes, that a name with a space, a
  name beginning with `;`, and a non-ASCII name are all reported, while a
  tracked file removed from the worktree is reported as `Missing from worktree`
- [x] 2.3 Add `check-format.bat` and rewrite `code-format.bat` with the same
  selection, reporting and exit status, using `pushd "%~dp0"`,
  `for /f "eol=| delims="`, `git -c "core.quotePath=false" ls-files`, and
  `where clang-format`. Verify on Windows: exit 0 on the formatted tree; exit 1
  naming a mis-formatted tracked file and leaving it unchanged; an untracked
  `.c` file and an untracked directory are untouched by `code-format.bat`; a
  tracked file whose path contains a space and one beginning with `;` are both
  detected and formatted; a tracked file removed from the worktree is reported
  as missing; and with `PATH` set to only `C:\Windows\System32` plus Git's
  `cmd` directory both scripts exit 1 naming the missing tool
- [x] 2.4 Verify both check scripts fail closed: from a temporary Git
  repository with no `.c`/`.h` files, `check-format.sh` and `check-format.bat`
  exit 1 rather than reporting success

## 3. Documentation

- [x] 3.1 Update the `AGENTS.md` *Lint Commands* section: state that
  `code-format.bat`/`./code-format.sh` rewrite only tracked `.c`/`.h` files and
  can be run at any time, document `check-format.bat`/`./check-format.sh` as
  the non-destructive gate with its exit contract, and record that the current
  baseline is `clang-format 22.1.8` (a different major version may report
  different files, and upgrading is a deliberate reformat). Verify every
  command named in the section runs as written and that
  `git ls-files --eol check-format.sh check-format.bat code-format.sh
  code-format.bat` reports `i/lf`/`w/lf` for the `.sh` files and
  `i/lf`/`w/crlf` for the `.bat` files, and that `git ls-files -s
  check-format.sh code-format.sh` reports mode `100755`

## 4. Integration validation

- [x] 4.1 Run `run-tests-windows-amd64.bat`, `check-format.bat` and
  `check-build-scripts.sh` (Git Bash). Verify the suite summary reports zero
  failures (`passed=49 failed=0 skipped=5`), both checks exit 0, and
  `git status --short` afterwards lists only the change's own files
- [x] 4.2 Run the full Linux suite in WSL (`./run-tests-linux-amd64.sh`) and
  `./check-build-scripts.sh`; WSL has no `clang-format`, so `./check-format.sh`
  there verifies the fail-closed path (exit 1 with the missing-tool
  diagnostic) while the same POSIX script runs its clean path from Git Bash.
  Verify the suite summary reports zero failures
  (`passed=51 failed=0 skipped=3`), the build-script check exits 0, and both
  check variants exit 0 where `clang-format` is available
- [x] 4.3 Run `openspec validate add-format-check-gate --strict` and confirm it
  passes

## Workflow follow-up

- Run the `AGENTS.md` pre-push gate: vendor into `../fundamental-cli`
  (`./vendor-fundamental.sh`) and run both `smoke-test-windows-amd64.bat` and
  `./smoke-test-linux-amd64.sh`.
- Archive the change with `openspec archive` after review, QA and security
  review are green.
- Commit the reformat as its own whitespace-only commit first, then the gate,
  documentation and artifacts, and push.
- Post the verification evidence on GitHub issue #29 and close it.