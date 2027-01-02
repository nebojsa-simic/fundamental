#!/bin/bash
# Plan the releases that are due for the commits on the current branch.
#
# Usage:
#   scripts/plan-release.sh <output-dir>
#
# Environment:
#   GITHUB_REPOSITORY  owner/repo used for the commits/{sha}/pulls lookup.
#   GH_TOKEN           token used by the gh CLI (when not already authenticated).
#
# The plan walks first-parent history from the latest reachable vX.Y.Z tag
# (or from the first commit when no tag exists) up to HEAD, oldest to newest.
# Commits are skipped when their message contains `[skip release]` or when
# they already carry a vX.Y.Z tag. Every remaining commit is resolved through
# the GitHub API `repos/{owner}/{repo}/commits/{sha}/pulls` endpoint to find
# the merged pull request whose head branch decides the SemVer bump:
#
#   major/*    -> major
#   feature/*  -> minor
#   otherwise  -> patch (including commits with no associated pull request)
#
# The base version is the highest reachable vX.Y.Z tag, or 0.0.0 when the
# repository has no vX.Y.Z tag. Candidate versions in candidates.tsv are
# planned sequentially from that base assuming every candidate is released;
# the release step recomputes the version from the latest tag at release time
# so a skipped/failed commit does not reserve a version.
#
# Output files written to <output-dir>:
#   base.tsv        <base-tag|-> <TAB> <base-version>
#   candidates.tsv  one row per releasable commit, oldest to newest:
#                   sha<TAB>bump<TAB>version<TAB>branch<TAB>number<TAB>title<TAB>url<TAB>subject
#                   Branch "-" and number 0 mark a commit with no pull request.
#   matrix.json     JSON array of candidate commit SHAs (for the verify matrix)
#   skipped.tsv     skipped commits: sha<TAB>reason<TAB>subject
#
# Exits non-zero with a diagnostic when the repository or arguments are
# invalid, when a git tag/list query fails, or when a pull-request lookup
# fails; tag enumeration errors are never treated as an empty tag set. Fixture
# tests provide a fake `gh` on PATH so no network access is needed.

set -euo pipefail

usage() {
    echo "Usage: scripts/plan-release.sh <output-dir>"
}

fail() {
    echo "ERROR: release planning failed: $*" >&2
    exit 1
}

if [ "$#" -ne 1 ]; then
    usage >&2
    fail "expected 1 argument, got $#"
fi

out_dir="$1"
if [ -z "$out_dir" ]; then
    fail "output directory argument is empty"
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! REPO_ROOT="$(git -C "$SCRIPT_DIR/.." rev-parse --show-toplevel 2>/dev/null)"; then
    fail "cannot locate the Git repository root from $SCRIPT_DIR"
fi

REPOSITORY="${GITHUB_REPOSITORY:-}"
if [ -z "$REPOSITORY" ]; then
    fail "GITHUB_REPOSITORY is required for the commits/{sha}/pulls lookup"
fi

if ! mkdir -p -- "$out_dir"; then
    fail "cannot create output directory: $out_dir"
fi
if ! out_abs="$(cd -- "$out_dir" && pwd)"; then
    fail "cannot enter output directory: $out_dir"
fi

PR_JQ='.[0] // {} | [ (.head.ref // "-"), ((.number // 0) | tostring), ((.title // "-") | gsub("[\t\r\n]"; " ") | if . == "" then "-" else . end), (.html_url // "-") ] | @tsv'

semver_tag_re='^v[0-9]+\.[0-9]+\.[0-9]+$'

read_version() {
    local value="$1"
    local major minor patch
    IFS=. read -r major minor patch <<< "$value"
    printf '%s %s %s\n' "$((10#$major))" "$((10#$minor))" "$((10#$patch))"
}

version_gt() {
    local a="$1" b="$2"
    local a_major a_minor a_patch b_major b_minor b_patch
    read -r a_major a_minor a_patch <<< "$(read_version "$a")"
    read -r b_major b_minor b_patch <<< "$(read_version "$b")"
    if [ "$a_major" -ne "$b_major" ]; then
        [ "$a_major" -gt "$b_major" ]
        return
    fi
    if [ "$a_minor" -ne "$b_minor" ]; then
        [ "$a_minor" -gt "$b_minor" ]
        return
    fi
    [ "$a_patch" -gt "$b_patch" ]
}

bump_version() {
    local value="$1" bump="$2"
    local major minor patch
    read -r major minor patch <<< "$(read_version "$value")"
    case "$bump" in
        major)
            major=$((major + 1))
            minor=0
            patch=0
            ;;
        minor)
            minor=$((minor + 1))
            patch=0
            ;;
        patch)
            patch=$((patch + 1))
            ;;
        *)
            fail "unknown bump '$bump'"
            ;;
    esac
    printf '%s.%s.%s\n' "$major" "$minor" "$patch"
}

sanitize_field() {
    local value="$1"
    value="${value//$'\t'/ }"
    value="${value//$'\r'/ }"
    value="${value//$'\n'/ }"
    if [ -z "$value" ]; then
        value="-"
    fi
    printf '%s' "$value"
}

# Highest reachable vX.Y.Z tag becomes the base.
if ! merged_tags="$(git -C "$REPO_ROOT" tag --merged HEAD)"; then
    fail "git tag --merged HEAD failed"
fi
latest_tag=""
latest_version="0.0.0"
while IFS= read -r tag; do
    [ -n "$tag" ] || continue
    if [[ ! "$tag" =~ $semver_tag_re ]]; then
        continue
    fi
    version="${tag#v}"
    if [ -z "$latest_tag" ] || version_gt "$version" "$latest_version"; then
        latest_tag="$tag"
        latest_version="$version"
    fi
done <<< "$merged_tags"

if [ -n "$latest_tag" ]; then
    if ! commits="$(git -C "$REPO_ROOT" rev-list --first-parent --reverse "${latest_tag}..HEAD")"; then
        fail "git rev-list ${latest_tag}..HEAD failed"
    fi
else
    if ! commits="$(git -C "$REPO_ROOT" rev-list --first-parent --reverse HEAD)"; then
        fail "git rev-list HEAD failed"
    fi
fi

base_file="$out_abs/base.tsv"
candidates_file="$out_abs/candidates.tsv"
skipped_file="$out_abs/skipped.tsv"
matrix_file="$out_abs/matrix.json"

printf '%s\t%s\n' "${latest_tag:--}" "$latest_version" > "$base_file"
: > "$candidates_file"
: > "$skipped_file"

current_version="$latest_version"
declare -a candidate_shas=()
candidate_count=0
skipped_count=0

while IFS= read -r sha; do
    [ -n "$sha" ] || continue

    subject="$(sanitize_field "$(git -C "$REPO_ROOT" show -s --format=%s "$sha")")"
    message="$(git -C "$REPO_ROOT" show -s --format=%B "$sha")"

    if [[ "$message" == *"[skip release]"* ]]; then
        printf '%s\tskip-marker\t%s\n' "$sha" "$subject" >> "$skipped_file"
        skipped_count=$((skipped_count + 1))
        continue
    fi

    if ! tags_at="$(git -C "$REPO_ROOT" tag --points-at "$sha")"; then
        fail "git tag --points-at $sha failed"
    fi
    tagged_semver=""
    while IFS= read -r tag_at; do
        [ -n "$tag_at" ] || continue
        if [[ "$tag_at" =~ $semver_tag_re ]]; then
            tagged_semver="$tag_at"
            break
        fi
    done <<< "$tags_at"

    if [ -n "$tagged_semver" ]; then
        printf '%s\talready-tagged:%s\t%s\n' "$sha" "$tagged_semver" "$subject" >> "$skipped_file"
        skipped_count=$((skipped_count + 1))
        continue
    fi

    if ! pr_line="$(gh api "repos/${REPOSITORY}/commits/${sha}/pulls" --jq "$PR_JQ")"; then
        fail "failed to resolve pull request for commit $sha via commits/$sha/pulls"
    fi

    IFS=$'\t' read -r branch number title url <<< "$pr_line"
    branch="${branch:--}"
    number="${number:-0}"
    title="${title:--}"
    url="${url:--}"
    branch="$(sanitize_field "$branch")"
    number="$(sanitize_field "$number")"
    title="$(sanitize_field "$title")"
    url="$(sanitize_field "$url")"

    if [ "$branch" = "-" ] || [ "$number" = "0" ]; then
        branch="-"
        number="0"
        title="-"
        url="-"
        bump="patch"
    else
        case "$branch" in
            major/*) bump="major" ;;
            feature/*) bump="minor" ;;
            *) bump="patch" ;;
        esac
    fi

    current_version="$(bump_version "$current_version" "$bump")"
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$sha" "$bump" "$current_version" "$branch" "$number" "$title" "$url" "$subject" >> "$candidates_file"
    candidate_shas+=("$sha")
    candidate_count=$((candidate_count + 1))
done <<< "$commits"

{
    printf '['
    first=1
    for sha in "${candidate_shas[@]}"; do
        if [ "$first" -eq 1 ]; then
            first=0
        else
            printf ','
        fi
        printf '"%s"' "$sha"
    done
    printf ']\n'
} > "$matrix_file"

echo "Release plan: base ${latest_tag:-none} (${latest_version}), ${candidate_count} candidate(s), ${skipped_count} skipped"
while IFS=$'\t' read -r sha bump version branch number title url subject; do
    [ -n "$sha" ] || continue
    echo "  candidate $version ($bump) $sha ${branch} ${title}"
done < "$candidates_file"
while IFS=$'\t' read -r sha reason subject; do
    [ -n "$sha" ] || continue
    echo "  skipped $sha ($reason) ${subject}"
done < "$skipped_file"
