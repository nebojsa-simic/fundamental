#!/bin/bash
# Self-test for scripts/package-release.sh and scripts/validate-release-archive.sh.
#
# Creates a temporary git fixture repository outside the working tree (with
# copies of both scripts under scripts/ and selected fixture paths including a
# regular file, an executable file, and a nested src/tools/x.c path), then
# exercises the positive packaging/validation flow and injected negative cases
# (missing files, forbidden top-level path, bad/malformed checksum manifests,
# content/mode mismatches, extra entries, version/prefix mismatch, and usage
# errors).
#
# Every assertion prints a PASS or FAIL line; the script exits non-zero if any
# assertion fails and removes its temporary directory on exit.
#
# Usage: bash ./scripts/test-release-archive.sh

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PACKAGE_SCRIPT="$SCRIPT_DIR/package-release.sh"
VALIDATE_SCRIPT="$SCRIPT_DIR/validate-release-archive.sh"

if [ ! -f "$PACKAGE_SCRIPT" ] || [ ! -f "$VALIDATE_SCRIPT" ]; then
    echo "ERROR: package-release.sh and validate-release-archive.sh must be next to this script" >&2
    exit 1
fi

tmp_root="${TMPDIR:-/tmp}"
if ! TMP_DIR="$(mktemp -d "$tmp_root/fundamental-release-selftest.XXXXXX")"; then
    echo "ERROR: cannot create temporary directory under $tmp_root" >&2
    exit 1
fi
cleanup() {
    rm -rf -- "$TMP_DIR"
}
trap cleanup EXIT

PASS_COUNT=0
FAIL_COUNT=0

pass() {
    PASS_COUNT=$((PASS_COUNT + 1))
    echo "PASS: $1"
}

fail_test() {
    FAIL_COUNT=$((FAIL_COUNT + 1))
    echo "FAIL: $1" >&2
}

assert_success() {
    local desc="$1"
    shift
    local out rc
    if out="$("$@" 2>&1)"; then
        rc=0
    else
        rc=$?
    fi
    if [ "$rc" -eq 0 ]; then
        pass "$desc"
    else
        fail_test "$desc (exit $rc): $out"
    fi
}

assert_failure_contains() {
    local desc="$1"
    local expected="$2"
    shift 2
    local out rc
    if out="$("$@" 2>&1)"; then
        rc=0
    else
        rc=$?
    fi
    if [ "$rc" -eq 0 ]; then
        fail_test "$desc (expected non-zero exit, got 0): $out"
        return
    fi
    case "$out" in
        *"$expected"*)
            pass "$desc"
            ;;
        *)
            fail_test "$desc (exit $rc, missing '$expected'): $out"
            ;;
    esac
}

sha_digest() {
    sha256sum -- "$1" | awk '{print $1}'
}

write_manifest() {
    local archive="$1"
    local sha_file="$2"
    local digest
    digest="$(sha_digest "$archive")"
    if ! [[ "$digest" =~ ^[0-9a-f]{64}$ ]]; then
        return 1
    fi
    printf '%s  %s\n' "$digest" "fundamental-src.tar.gz" > "$sha_file"
}

check_manifest_exact() {
    local sha_file="$1"
    local manifest digest expected_file
    manifest="$(cat -- "$sha_file")"
    local re='^([0-9a-f]{64})  fundamental-src\.tar\.gz$'
    if ! [[ "$manifest" =~ $re ]]; then
        return 1
    fi
    digest="${BASH_REMATCH[1]}"
    expected_file="$TMP_DIR/expected-manifest"
    printf '%s  %s\n' "$digest" "fundamental-src.tar.gz" > "$expected_file"
    cmp -s -- "$sha_file" "$expected_file"
}

check_sha256sum() {
    (cd -- "$1" && sha256sum -c fundamental-src.tar.gz.sha256 >/dev/null)
}

# --- Temporary fixture repository ----------------------------------------
FIXTURE="$TMP_DIR/fixture repo"
mkdir -p "$FIXTURE/scripts" "$FIXTURE/arch" "$FIXTURE/include" \
    "$FIXTURE/src/tools" "$FIXTURE/.opencode/skills"
cp -- "$PACKAGE_SCRIPT" "$FIXTURE/scripts/package-release.sh"
cp -- "$VALIDATE_SCRIPT" "$FIXTURE/scripts/validate-release-archive.sh"
printf 'int arch_symbol(void) { return 0; }\n' > "$FIXTURE/arch/a.c"
printf 'int include_value = 1;\n' > "$FIXTURE/include/a.h"
printf 'int main(void) { return 0; }\n' > "$FIXTURE/src/main.c"
printf '#!/bin/sh\necho fixture\n' > "$FIXTURE/src/exec.sh"
printf 'int nested_tools(void) { return 0; }\n' > "$FIXTURE/src/tools/x.c"
printf 'skill\n' > "$FIXTURE/.opencode/skills/skill.md"
printf 'fixture readme\n' > "$FIXTURE/README.md"
printf 'fixture license\n' > "$FIXTURE/LICENSE"
printf '*.sh text eol=lf\n' > "$FIXTURE/.gitattributes"

FIXTURE_PACKAGE="$FIXTURE/scripts/package-release.sh"
FIXTURE_VALIDATE="$FIXTURE/scripts/validate-release-archive.sh"

git -C "$FIXTURE" init -q
git -C "$FIXTURE" config user.name "Release Archive Test"
git -C "$FIXTURE" config user.email "release-archive-test@example.invalid"
git -C "$FIXTURE" config core.autocrlf false
git -C "$FIXTURE" config commit.gpgsign false
git -C "$FIXTURE" add -- .gitattributes README.md LICENSE arch include src .opencode/skills
git -C "$FIXTURE" update-index --chmod=+x src/exec.sh
git -C "$FIXTURE" commit -q -m "fixture"

declare -A BASE_MODES=()
while IFS= read -r line; do
    meta="${line%%$'\t'*}"
    rel="${line#*$'\t'}"
    mode="${meta%% *}"
    BASE_MODES["$rel"]="$mode"
done < <(git -C "$FIXTURE" ls-tree -r HEAD -- arch include src .opencode/skills README.md LICENSE)

if [ "${BASE_MODES[src/exec.sh]:-}" != "100755" ]; then
    echo "ERROR: fixture setup failed: src/exec.sh is not mode 100755 in the fixture tree" >&2
    exit 1
fi

# Extract a copy of the base archive and repack it with the commit-tree modes
# (the fixture archive contains one 100755 file). Optional override turns one
# relative path into 755 or 644 to exercise mode-mismatch validation.
repack_with_manifest() {
    local dest_dir="$1"
    local tree_dir="$2"
    local override_rel="${3:-}"
    local override_mode="${4:-}"
    local root="fundamental-v1.0.0"
    local dirs_list="$TMP_DIR/repack-dirs.list"
    local regular_list="$TMP_DIR/repack-regular.list"
    local exec_list="$TMP_DIR/repack-exec.list"
    local tar_file="$dest_dir/.repack.tar"
    local full rel path_rel mode

    : > "$dirs_list"
    : > "$regular_list"
    : > "$exec_list"

    while IFS= read -r -d '' full; do
        rel="${full#"$tree_dir"}"
        rel="${rel#/}"
        printf '%s\0' "$rel" >> "$dirs_list"
    done < <(find "$tree_dir/$root" -type d -print0)

    while IFS= read -r -d '' full; do
        rel="${full#"$tree_dir"}"
        rel="${rel#/}"
        path_rel="${rel#"$root/"}"
        mode=""
        if [ -n "$override_rel" ] && [ "$path_rel" = "$override_rel" ]; then
            mode="$override_mode"
        elif [ -n "${BASE_MODES[$path_rel]+x}" ]; then
            if [ "${BASE_MODES[$path_rel]}" = "100755" ]; then
                mode="755"
            else
                mode="644"
            fi
        else
            mode="644"
        fi
        if [ "$mode" = "755" ]; then
            printf '%s\0' "$rel" >> "$exec_list"
        else
            printf '%s\0' "$rel" >> "$regular_list"
        fi
    done < <(find "$tree_dir/$root" -type f -print0)

    rm -f -- "$tar_file"
    tar --no-recursion --null --mode=755 -cf "$tar_file" -C "$tree_dir" -T "$dirs_list" || return 1
    if [ -s "$regular_list" ]; then
        tar --no-recursion --null --mode=644 -rf "$tar_file" -C "$tree_dir" -T "$regular_list" || return 1
    fi
    if [ -s "$exec_list" ]; then
        tar --no-recursion --null --mode=755 -rf "$tar_file" -C "$tree_dir" -T "$exec_list" || return 1
    fi
    gzip -n < "$tar_file" > "$dest_dir/fundamental-src.tar.gz" || return 1
    rm -f -- "$tar_file"
    write_manifest "$dest_dir/fundamental-src.tar.gz" "$dest_dir/fundamental-src.tar.gz.sha256" || return 1
}

new_case() {
    local name="$1"
    CASE_DIR="$TMP_DIR/case-$name"
    CASE_TREE="$TMP_DIR/tree-$name"
    mkdir -p "$CASE_DIR" "$CASE_TREE"
    tar -xzf "$BASE_ARCHIVE" -C "$CASE_TREE"
}

copy_valid_case() {
    local name="$1"
    CASE_DIR="$TMP_DIR/case-$name"
    mkdir -p "$CASE_DIR"
    cp -- "$BASE_ARCHIVE" "$CASE_DIR/fundamental-src.tar.gz"
    cp -- "$BASE_SHA" "$CASE_DIR/fundamental-src.tar.gz.sha256"
}

# --- Positive cases -------------------------------------------------------
BASE_OUT="$TMP_DIR/out valid"
assert_success "package fixture commit 1.0.0 into output dir with spaces" \
    bash "$FIXTURE_PACKAGE" HEAD 1.0.0 "$BASE_OUT"

BASE_ARCHIVE="$BASE_OUT/fundamental-src.tar.gz"
BASE_SHA="$BASE_OUT/fundamental-src.tar.gz.sha256"
if [ ! -f "$BASE_ARCHIVE" ] || [ ! -f "$BASE_SHA" ]; then
    fail_test "fixture archive and checksum manifest were created"
    echo "Self-test failed during setup" >&2
    exit 1
fi
pass "fixture archive and checksum manifest were created"

assert_success "validate valid archive (includes nested src/tools/x.c and executable src/exec.sh)" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$BASE_OUT"

if check_manifest_exact "$BASE_SHA"; then
    pass "checksum manifest is exactly '<64 lowercase hex>  fundamental-src.tar.gz\\n'"
else
    fail_test "checksum manifest is exactly '<64 lowercase hex>  fundamental-src.tar.gz\\n'"
fi

assert_success "sha256sum -c succeeds on the checksum manifest" check_sha256sum "$BASE_OUT"

SECOND_OUT="$TMP_DIR/out second"
assert_success "second package run into a separate output dir" \
    bash "$FIXTURE_PACKAGE" HEAD 1.0.0 "$SECOND_OUT"
if [ -f "$SECOND_OUT/fundamental-src.tar.gz" ] && \
        [ -f "$SECOND_OUT/fundamental-src.tar.gz.sha256" ] && \
        cmp -s -- "$BASE_ARCHIVE" "$SECOND_OUT/fundamental-src.tar.gz" && \
        cmp -s -- "$BASE_SHA" "$SECOND_OUT/fundamental-src.tar.gz.sha256"; then
    pass "archive bytes and digest are deterministic across runs"
else
    fail_test "archive bytes and digest are deterministic across runs"
fi

if entries="$(tar -tzf "$BASE_ARCHIVE")"; then
    top_dirs="$(printf '%s\n' "$entries" | awk -F/ 'NF > 0 {print $1}' | sort -u)"
    bad_entries="$(printf '%s\n' "$entries" | awk '/^fundamental-v1\.0\.0\// {next} {print}' | head -n 1)"
    if [ "$top_dirs" = "fundamental-v1.0.0" ] && [ -z "$bad_entries" ]; then
        pass "archive has the single top-level directory fundamental-v1.0.0/"
    else
        fail_test "archive has the single top-level directory fundamental-v1.0.0/ (top='$top_dirs' bad='$bad_entries')"
    fi
    if printf '%s\n' "$entries" | grep -qx 'fundamental-v1.0.0/src/tools/x.c'; then
        pass "archive listing includes nested selected path src/tools/x.c"
    else
        fail_test "archive listing includes nested selected path src/tools/x.c"
    fi
else
    fail_test "archive listing can be read with tar -tzf"
fi

if [ -z "$(find "$BASE_OUT" -maxdepth 1 -name '.fundamental-src*' -print)" ]; then
    pass "no temporary files or lock directory left in output dir"
else
    fail_test "no temporary files or lock directory left in output dir"
fi

# --- Negative cases -------------------------------------------------------
new_case missing-required
rm -- "$CASE_TREE/fundamental-v1.0.0/README.md"
repack_with_manifest "$CASE_DIR" "$CASE_TREE"
assert_failure_contains "missing required file (README.md) is rejected" \
    "required file missing from archive" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

new_case missing-selected
rm -- "$CASE_TREE/fundamental-v1.0.0/src/main.c"
repack_with_manifest "$CASE_DIR" "$CASE_TREE"
assert_failure_contains "missing selected file from commit tree is rejected" \
    "missing file from commit tree in archive: src/main.c" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

new_case forbidden-top-level-dir
mkdir -p "$CASE_TREE/fundamental-v1.0.0/tests"
printf 'evil\n' > "$CASE_TREE/fundamental-v1.0.0/tests/evil.txt"
repack_with_manifest "$CASE_DIR" "$CASE_TREE"
assert_failure_contains "forbidden top-level tests/ directory is rejected" \
    "forbidden top-level excluded path 'tests'" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

new_case forbidden-top-level-file
printf 'evil\n' > "$CASE_TREE/fundamental-v1.0.0/scripts"
repack_with_manifest "$CASE_DIR" "$CASE_TREE"
assert_failure_contains "forbidden top-level name used as a file is rejected" \
    "forbidden top-level excluded path 'scripts'" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

copy_valid_case bad-checksum
valid_digest="$(cut -c1-64 "$CASE_DIR/fundamental-src.tar.gz.sha256")"
if [ "${valid_digest:0:1}" = "0" ]; then
    wrong_digest="1${valid_digest:1}"
else
    wrong_digest="0${valid_digest:1}"
fi
printf '%s  %s\n' "$wrong_digest" "fundamental-src.tar.gz" > "$CASE_DIR/fundamental-src.tar.gz.sha256"
assert_failure_contains "bad checksum manifest digest is rejected" \
    "checksum mismatch for fundamental-src.tar.gz" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

new_case content-mismatch
printf 'tampered\n' >> "$CASE_TREE/fundamental-v1.0.0/src/main.c"
repack_with_manifest "$CASE_DIR" "$CASE_TREE"
assert_failure_contains "modified selected file content is rejected" \
    "content mismatch for 'src/main.c'" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

new_case mode-exec-to-nonexec
repack_with_manifest "$CASE_DIR" "$CASE_TREE" "src/exec.sh" "644"
assert_failure_contains "executable file archived non-executable is rejected" \
    "executable mode mismatch in archive for 'src/exec.sh'" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

new_case mode-regular-to-exec
repack_with_manifest "$CASE_DIR" "$CASE_TREE" "README.md" "755"
assert_failure_contains "regular file archived executable is rejected" \
    "executable mode mismatch in archive for 'README.md'" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

new_case extra-file
printf 'extra\n' > "$CASE_TREE/fundamental-v1.0.0/src/extra.c"
repack_with_manifest "$CASE_DIR" "$CASE_TREE"
assert_failure_contains "extra unexpected file entry is rejected" \
    "unexpected file entry not in commit tree: src/extra.c" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

copy_valid_case manifest-single-space
printf '%s %s\n' "$valid_digest" "fundamental-src.tar.gz" > "$CASE_DIR/fundamental-src.tar.gz.sha256"
assert_failure_contains "malformed manifest with one space is rejected" \
    "invalid checksum manifest" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

copy_valid_case manifest-binary-marker
printf '%s *%s\n' "$valid_digest" "fundamental-src.tar.gz" > "$CASE_DIR/fundamental-src.tar.gz.sha256"
assert_failure_contains "malformed manifest with binary * marker is rejected" \
    "invalid checksum manifest" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

copy_valid_case manifest-uppercase
upper_digest="$(printf '%s' "$valid_digest" | awk '{print toupper($0)}')"
printf '%s  %s\n' "$upper_digest" "fundamental-src.tar.gz" > "$CASE_DIR/fundamental-src.tar.gz.sha256"
assert_failure_contains "malformed manifest with uppercase hex is rejected" \
    "invalid checksum manifest" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

copy_valid_case manifest-missing-newline
printf '%s  %s' "$valid_digest" "fundamental-src.tar.gz" > "$CASE_DIR/fundamental-src.tar.gz.sha256"
assert_failure_contains "malformed manifest without trailing newline is rejected" \
    "invalid checksum manifest" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

copy_valid_case manifest-extra-line
printf '%s  %s\n%s  %s\n' "$valid_digest" "fundamental-src.tar.gz" \
    "$valid_digest" "fundamental-src.tar.gz" > "$CASE_DIR/fundamental-src.tar.gz.sha256"
assert_failure_contains "malformed manifest with an extra line is rejected" \
    "invalid checksum manifest" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$CASE_DIR"

copy_valid_case version-prefix-mismatch
assert_failure_contains "version/prefix mismatch is rejected" \
    "outside the required top-level directory" \
    bash "$FIXTURE_VALIDATE" HEAD 1.1.0 "$CASE_DIR"

# --- Usage and argument errors -------------------------------------------
USAGE_OUT="$TMP_DIR/usage out"
assert_failure_contains "package rejects bad version 1.0" \
    "invalid version" \
    bash "$FIXTURE_PACKAGE" HEAD 1.0 "$USAGE_OUT"
assert_failure_contains "package rejects unknown commit" \
    "does not resolve to a commit" \
    bash "$FIXTURE_PACKAGE" no-such-ref-xyz 1.0.0 "$USAGE_OUT"
assert_failure_contains "package rejects wrong argument count" \
    "expected 2 or 3 arguments" \
    bash "$FIXTURE_PACKAGE" HEAD

assert_failure_contains "validate rejects bad version 1.0" \
    "invalid version" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0 "$BASE_OUT"
assert_failure_contains "validate rejects unknown commit" \
    "does not resolve to a commit" \
    bash "$FIXTURE_VALIDATE" no-such-ref-xyz 1.0.0 "$BASE_OUT"
assert_failure_contains "validate rejects wrong argument count" \
    "expected 3 arguments" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0
assert_failure_contains "validate rejects missing archive directory" \
    "archive directory does not exist" \
    bash "$FIXTURE_VALIDATE" HEAD 1.0.0 "$TMP_DIR/no such dir"

if [ ! -e "$USAGE_OUT" ]; then
    pass "usage failures create no output directory"
else
    fail_test "usage failures create no output directory"
fi

echo "Release archive self-test: $PASS_COUNT passed, $FAIL_COUNT failed"
if [ "$FAIL_COUNT" -ne 0 ]; then
    exit 1
fi
exit 0
