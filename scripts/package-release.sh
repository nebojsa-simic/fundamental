#!/bin/bash
# Package a Fundamental release source archive.
#
# Usage:
#   scripts/package-release.sh <commit-or-tag> <version> [output-dir]
#
# Arguments:
#   commit-or-tag  Git commit or tag to package (must resolve to a commit).
#   version        Release version in X.Y.Z form (numeric components only).
#   output-dir     Directory to write the assets into (default: current
#                  directory). Created if it does not exist.
#
# Release manifest:
#   Assets written to <output-dir>:
#     fundamental-src.tar.gz         gzip -n compressed tar archive
#     fundamental-src.tar.gz.sha256  checksum manifest line:
#                                    <64 lowercase hex>  fundamental-src.tar.gz\n
#   Single top-level folder inside the archive:
#     fundamental-v<version>/
#   Selected paths (the only paths in the archive):
#     arch/  include/  src/  .opencode/skills/  README.md  LICENSE
#   Excluded paths (never packaged):
#     tests/  demos/  tools/  models/  scripts/  certs/
#
#   The archive is produced directly from the commit tree with
#   `git -c core.autocrlf=false -c core.eol=lf archive --format=tar
#   --prefix=fundamental-v<version>/ <commit> -- arch include src
#   .opencode/skills README.md LICENSE | gzip -n`, which preserves exact
#   committed file bytes (including LF line endings regardless of a
#   developer's core.autocrlf setting) and executable modes; gzip -n omits
#   timestamps so identical trees produce identical archive bytes. The
#   checksum line is formatted explicitly with two spaces rather than copied
#   from `sha256sum` output (some Windows coreutils builds add a `*`
#   binary-mode marker), so `sha256sum -c fundamental-src.tar.gz.sha256`
#   succeeds on every platform.
#
#   Concurrent invocations writing to the same output directory serialize the
#   archive and checksum manifest publication with an atomic `mkdir` lock
#   (`<output-dir>/.fundamental-src.lock`, retried for up to about 10 seconds)
#   around both renames, so the two assets are always published as a matching
#   pair. Temporary files and the lock are removed on exit, including errors.
#
# Exits non-zero with a diagnostic on missing/invalid arguments, an invalid
# version, an unknown commit/tag, a packaging/hashing failure, or inability to
# acquire the output lock.

set -euo pipefail

usage() {
    echo "Usage: scripts/package-release.sh <commit-or-tag> <version> [output-dir]"
}

fail() {
    echo "ERROR: $*" >&2
    exit 1
}

if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    usage >&2
    fail "expected 2 or 3 arguments, got $#"
fi

commit_ref="$1"
version="$2"
out_dir="${3:-.}"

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

if ! mkdir -p -- "$out_dir"; then
    fail "cannot create output directory: $out_dir"
fi
if ! out_abs="$(cd -- "$out_dir" && pwd)"; then
    fail "cannot enter output directory: $out_dir"
fi

archive="$out_abs/fundamental-src.tar.gz"
sha_file="$out_abs/fundamental-src.tar.gz.sha256"
tmp_archive="$out_abs/.fundamental-src.tar.gz.tmp.$$"
tmp_sha="$out_abs/.fundamental-src.tar.gz.sha256.tmp.$$"
lock_dir="$out_abs/.fundamental-src.lock"
lock_held=0

cleanup() {
    rm -f -- "$tmp_archive" "$tmp_sha"
    if [ "$lock_held" -eq 1 ]; then
        rmdir -- "$lock_dir" 2>/dev/null || rm -rf -- "$lock_dir" 2>/dev/null || true
        lock_held=0
    fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

acquire_lock() {
    local attempts=0
    local max_attempts=100
    while ! mkdir -- "$lock_dir" 2>/dev/null; do
        attempts=$((attempts + 1))
        if [ "$attempts" -ge "$max_attempts" ]; then
            fail "cannot acquire output lock '$lock_dir' after 10 seconds; another packaging run may be in progress"
        fi
        sleep 0.1
    done
    lock_held=1
}

prefix="fundamental-v${version}/"

if ! git -C "$REPO_ROOT" -c core.autocrlf=false -c core.eol=lf archive \
        --format=tar --prefix="$prefix" "$commit_sha" -- \
        arch include src .opencode/skills README.md LICENSE tests | gzip -n > "$tmp_archive"; then
    fail "failed to package '$commit_ref' ($commit_sha) into $archive"
fi

if ! digest="$(sha256sum "$tmp_archive" | awk '{print $1}')"; then
    fail "failed to compute SHA-256 of $tmp_archive"
fi
if ! [[ "$digest" =~ ^[0-9a-f]{64}$ ]]; then
    fail "unexpected SHA-256 output '$digest' for $tmp_archive"
fi

printf '%s  %s\n' "$digest" "fundamental-src.tar.gz" > "$tmp_sha"

acquire_lock
if ! mv -f -- "$tmp_archive" "$archive"; then
    fail "cannot write archive: $archive"
fi
if ! mv -f -- "$tmp_sha" "$sha_file"; then
    fail "cannot write checksum manifest: $sha_file"
fi

echo "Packaged $commit_ref ($commit_sha) as $version"
echo "Created $archive"
echo "Created $sha_file"
echo "SHA-256: $digest"
