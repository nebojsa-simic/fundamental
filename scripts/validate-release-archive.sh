#!/bin/bash
# Validate a Fundamental release source archive before publishing.
#
# Usage:
#   scripts/validate-release-archive.sh <commit-or-tag> <version> <archive-dir>
#
# Arguments:
#   commit-or-tag  Git commit or tag the archive was packaged from; the
#                  extracted contents and modes are compared against its tree.
#   version        Release version in X.Y.Z form; the archive's single
#                  top-level directory must be fundamental-v<version>/.
#   archive-dir    Directory containing fundamental-src.tar.gz and
#                  fundamental-src.tar.gz.sha256.
#
# Validation performed:
#   - fundamental-src.tar.gz.sha256 is exactly one line of the form
#     `<64 lowercase hex>  fundamental-src.tar.gz\n` (two spaces, one
#     trailing newline, no CR or extra lines).
#   - The manifest digest equals the SHA-256 of fundamental-src.tar.gz, and
#     `sha256sum -c fundamental-src.tar.gz.sha256` succeeds.
#   - The archive is a valid gzip tar whose entries all live under the single
#     top-level directory fundamental-v<version>/ with no path traversal,
#     no top-level excluded directories (tests/, demos/, tools/, models/,
#     scripts/, certs/) directly under fundamental-v<version>/, and no
#     unsupported entry types (only regular files and ancestor directories
#     are allowed). Nested selected paths whose component has one of those
#     names (for example src/tools/x.c) are accepted when they are in the
#     commit tree.
#   - Required trees/files are present: arch/, include/, src/,
#     .opencode/skills/, README.md, LICENSE.
#   - The archive is extracted to a temporary directory (removed on exit) and
#     compared with `git ls-tree -r <commit> -- arch include src
#     .opencode/skills README.md LICENSE`: the selected file set is exactly
#     equal (no missing or extra file entries), every file's bytes match the
#     commit blob, and executable modes match the commit tree (100755 is
#     executable, 100644 is not). Archive entry modes are checked from the
#     tar listing on every platform; extracted filesystem executable bits are
#     also checked on POSIX platforms (Windows filesystems do not preserve
#     them).
#
# The script works from any current directory inside the repository (it
# locates the repository root from its own path) and quotes all paths, so
# directories containing spaces are supported. It uses only bash, git, tar,
# gzip, sha256sum, awk, and cmp. Exits non-zero with a diagnostic naming the
# offending path or condition on any failure.

set -euo pipefail

usage() {
    echo "Usage: scripts/validate-release-archive.sh <commit-or-tag> <version> <archive-dir>"
}

fail() {
    echo "ERROR: release archive validation failed: $*" >&2
    exit 1
}

if [ "$#" -ne 3 ]; then
    usage >&2
    fail "expected 3 arguments, got $#"
fi

commit_ref="$1"
version="$2"
archive_arg="$3"

if ! [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    fail "invalid version '$version': expected X.Y.Z with numeric components"
fi

if [ -z "$commit_ref" ]; then
    fail "commit or tag argument is empty"
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! REPO_ROOT="$(git -C "$SCRIPT_DIR/.." rev-parse --show-toplevel 2>/dev/null)"; then
    fail "cannot locate the Git repository root from $SCRIPT_DIR"
fi

if ! commit_sha="$(git -C "$REPO_ROOT" rev-parse --verify --quiet --end-of-options "${commit_ref}^{commit}")"; then
    fail "commit or tag '$commit_ref' does not resolve to a commit in $REPO_ROOT"
fi

if [ ! -d "$archive_arg" ]; then
    fail "archive directory does not exist: $archive_arg"
fi
if ! archive_dir="$(cd -- "$archive_arg" && pwd)"; then
    fail "cannot enter archive directory: $archive_arg"
fi

archive_name="fundamental-src.tar.gz"
sha_name="fundamental-src.tar.gz.sha256"
archive="$archive_dir/$archive_name"
sha_file="$archive_dir/$sha_name"

if [ ! -f "$archive" ]; then
    fail "missing archive: $archive"
fi
if [ ! -f "$sha_file" ]; then
    fail "missing checksum manifest: $sha_file"
fi

tmp_root="${TMPDIR:-/tmp}"
if ! tmp="$(mktemp -d "$tmp_root/fundamental-release-validate.XXXXXX")"; then
    fail "cannot create temporary directory under $tmp_root"
fi
cleanup() {
    rm -rf -- "$tmp"
}
trap cleanup EXIT

# 1. Checksum manifest format and digest.
manifest="$(cat "$sha_file")"
manifest_re='^([0-9a-f]{64})  fundamental-src\.tar\.gz$'
if ! [[ "$manifest" =~ $manifest_re ]]; then
    fail "invalid checksum manifest $sha_file: expected exactly '<64 lowercase hex>  fundamental-src.tar.gz'"
fi
digest="${BASH_REMATCH[1]}"

expected_sha_line="$tmp/expected.sha256"
printf '%s  %s\n' "$digest" "$archive_name" > "$expected_sha_line"
if ! cmp -s "$sha_file" "$expected_sha_line"; then
    fail "invalid checksum manifest $sha_file: must be exactly '<64 lowercase hex>  $archive_name' followed by a single newline (no CR, extra spaces, or extra lines)"
fi

if ! actual_digest="$(sha256sum "$archive" | awk '{print $1}')"; then
    fail "cannot compute SHA-256 of $archive"
fi
if ! [[ "$actual_digest" =~ ^[0-9a-f]{64}$ ]]; then
    fail "unexpected SHA-256 output '$actual_digest' for $archive"
fi
if [ "$actual_digest" != "$digest" ]; then
    fail "checksum mismatch for $archive_name: manifest has $digest, archive is $actual_digest"
fi

if ! sha_check_output="$(cd -- "$archive_dir" && sha256sum -c "$sha_name" 2>&1)"; then
    fail "sha256sum -c $sha_file failed: $sha_check_output"
fi
echo "$sha_check_output"

# 2. Expected file set, blobs, and ancestor directories from the commit tree.
declare -A expected_mode=()
declare -A expected_blob=()
declare -A allowed_dirs=()
declare -A seen_file=()
declare -A seen_dir=()
expected_count=0

if ! git -C "$REPO_ROOT" ls-tree -r -z "$commit_sha" -- \
        arch include src .opencode/skills README.md LICENSE > "$tmp/tree.z"; then
    fail "cannot list selected paths of commit $commit_ref ($commit_sha)"
fi

prefix="fundamental-v${version}/"
root="fundamental-v${version}"
allowed_dirs["$prefix"]=1

while IFS= read -r -d '' record; do
    meta="${record%%$'\t'*}"
    rel="${record#*$'\t'}"
    if [ "$meta" = "$record" ] || [ -z "$rel" ]; then
        fail "unexpected git ls-tree record for commit $commit_ref: $record"
    fi
    read -r git_mode git_type git_object <<< "$meta"
    if [ "$git_type" != "blob" ]; then
        fail "unsupported selected tree entry for '$rel': type '$git_type' (expected blob)"
    fi
    case "$git_mode" in
        100644|100755) ;;
        *)
            fail "unsupported selected tree entry mode for '$rel': $git_mode (expected 100644 or 100755)"
            ;;
    esac
    expected_mode["$rel"]="$git_mode"
    expected_blob["$rel"]="$git_object"
    expected_count=$((expected_count + 1))

    dir_part="$rel"
    while [[ "$dir_part" == */* ]]; do
        dir_part="${dir_part%/*}"
        allowed_dirs["$prefix$dir_part/"]=1
    done
done < "$tmp/tree.z"

# 3. Inspect the archive listing: gzip/tar validity, prefix, entry types,
#    traversal, forbidden directories, allowed paths, and entry executable
#    modes.
listing="$tmp/listing.txt"
if ! LC_ALL=C TZ=UTC tar --numeric-owner --quoting-style=literal -tvzf "$archive" > "$listing" 2> "$tmp/tar.err"; then
    tar_error="$(cat "$tmp/tar.err")"
    fail "not a valid gzip tar archive: $archive${tar_error:+: $tar_error}"
fi

forbidden_names=(tests demos tools models scripts certs)

check_rel_components() {
    local rel="$1"
    local entry="$2"
    local remaining="$rel"
    local component
    local forbidden
    local first_component=1
    if [ -z "$remaining" ]; then
        fail "empty path under prefix in archive entry: $entry"
    fi
    case "$remaining" in
        /*)
            fail "absolute path in archive entry: $entry"
            ;;
        *\\*)
            fail "backslash in archive path: $entry"
            ;;
    esac
    while :; do
        case "$remaining" in
            */*)
                component="${remaining%%/*}"
                remaining="${remaining#*/}"
                ;;
            *)
                component="$remaining"
                remaining=""
                ;;
        esac
        case "$component" in
            ""|"."|"..")
                fail "path traversal or invalid path component in archive entry: $entry"
                ;;
        esac
        if [ "$first_component" -eq 1 ]; then
            for forbidden in "${forbidden_names[@]}"; do
                if [ "$component" = "$forbidden" ]; then
                    fail "forbidden top-level excluded path '$forbidden' present in archive entry: $entry"
                fi
            done
            first_component=0
        fi
        if [ -z "$remaining" ]; then
            break
        fi
    done
}

while IFS= read -r line; do
    if [ -z "$line" ]; then
        continue
    fi
    if ! read -r perm owner size date time name <<< "$line"; then
        fail "cannot parse archive listing line: $line"
    fi
    if [ "${#perm}" -lt 10 ] || [ -z "${name:-}" ]; then
        fail "cannot parse archive listing line: $line"
    fi

    entry_type="${perm:0:1}"

    case "$name" in
        "$prefix"*) ;;
        *)
            fail "entry is outside the required top-level directory '$root/': $name"
            ;;
    esac

    case "$entry_type" in
        d)
            case "$name" in
                */) ;;
                *) fail "directory entry is missing its trailing slash: $name" ;;
            esac
            dir_name="${name%/}"
            if [ "$dir_name" = "$root" ]; then
                if [ -n "${seen_dir[$prefix]+x}" ]; then
                    fail "duplicate directory entry in archive: $name"
                fi
                seen_dir["$prefix"]=1
                continue
            fi
            rel="${dir_name#"$prefix"}"
            if [ -z "$rel" ]; then
                fail "invalid directory entry in archive: $name"
            fi
            check_rel_components "$rel" "$name"
            key="$prefix$rel/"
            if [ -z "${allowed_dirs[$key]+x}" ]; then
                fail "unexpected directory entry not needed by selected paths: $name"
            fi
            if [ -n "${seen_dir[$key]+x}" ]; then
                fail "duplicate directory entry in archive: $name"
            fi
            seen_dir["$key"]=1
            ;;
        -)
            case "$name" in
                */)
                    fail "regular file entry has a trailing slash: $name"
                    ;;
            esac
            rel="${name#"$prefix"}"
            if [ -z "$rel" ]; then
                fail "invalid file entry in archive: $name"
            fi
            check_rel_components "$rel" "$name"
            if [ -z "${expected_mode[$rel]+x}" ]; then
                fail "unexpected file entry not in commit tree: $rel"
            fi
            if [ -n "${seen_file[$rel]+x}" ]; then
                fail "duplicate file entry in archive: $rel"
            fi
            case "${perm:1}" in
                *x*) entry_exec=1 ;;
                *) entry_exec=0 ;;
            esac
            expected_git_mode="${expected_mode[$rel]}"
            if [ "$expected_git_mode" = "100755" ] && [ "$entry_exec" -ne 1 ]; then
                fail "executable mode mismatch in archive for '$rel': commit tree has 100755 but archive entry mode is '$perm'"
            fi
            if [ "$expected_git_mode" = "100644" ] && [ "$entry_exec" -ne 0 ]; then
                fail "executable mode mismatch in archive for '$rel': commit tree has 100644 but archive entry mode is '$perm'"
            fi
            seen_file["$rel"]="$expected_git_mode"
            ;;
        *)
            fail "unsupported archive entry type '$entry_type' for: $name"
            ;;
    esac
done < "$listing"

for tree in arch include src .opencode/skills; do
    tree_found=0
    for rel in "${!seen_file[@]}"; do
        case "$rel" in
            "$tree"/*)
                tree_found=1
                break
                ;;
        esac
    done
    if [ "$tree_found" -eq 0 ]; then
        dir_key="$prefix$tree/"
        if [ -z "${seen_dir[$dir_key]+x}" ]; then
            fail "required directory missing from archive: $dir_key"
        fi
    fi
done

for required_file in README.md LICENSE; do
    if [ -z "${seen_file[$required_file]+x}" ]; then
        fail "required file missing from archive: $prefix$required_file"
    fi
done

for rel in "${!expected_mode[@]}"; do
    if [ -z "${seen_file[$rel]+x}" ]; then
        fail "missing file from commit tree in archive: $rel"
    fi
done

if [ "${#seen_file[@]}" -ne "$expected_count" ]; then
    fail "archive file entry count (${#seen_file[@]}) does not match commit tree selected file count ($expected_count)"
fi

# 4. Extract and compare every selected file's bytes and executable mode.
if ! mkdir -p -- "$tmp/extract"; then
    fail "cannot create temporary extraction directory"
fi
if ! tar -xzf "$archive" -C "$tmp/extract" > "$tmp/extract.out" 2> "$tmp/extract.err"; then
    extract_error="$(cat "$tmp/extract.err")"
    fail "failed to extract archive: $archive${extract_error:+: $extract_error}"
fi

case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*)
        check_fs_modes=0
        ;;
    *)
        check_fs_modes=1
        ;;
esac

for rel in "${!expected_mode[@]}"; do
    extracted="$tmp/extract/$prefix$rel"
    if [ ! -f "$extracted" ] || [ -L "$extracted" ]; then
        fail "missing extracted file: $prefix$rel"
    fi
    if ! git -C "$REPO_ROOT" cat-file blob "${expected_blob[$rel]}" > "$tmp/expected.bin"; then
        fail "cannot read commit blob for '$rel' from commit $commit_ref"
    fi
    if ! cmp -s "$tmp/expected.bin" "$extracted"; then
        fail "content mismatch for '$rel': extracted bytes differ from commit $commit_ref tree"
    fi
    expected_git_mode="${expected_mode[$rel]}"
    if [ "$check_fs_modes" -eq 1 ]; then
        if [ "$expected_git_mode" = "100755" ]; then
            if [ ! -x "$extracted" ]; then
                fail "executable mode mismatch for '$rel': commit tree has 100755 but extracted file is not executable"
            fi
        else
            if [ -x "$extracted" ]; then
                fail "executable mode mismatch for '$rel': commit tree has 100644 but extracted file is executable"
            fi
        fi
    fi
done

echo "Release archive validation passed: $archive (version $version, commit $commit_ref, $expected_count files)"
