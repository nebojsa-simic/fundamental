#!/bin/bash
# Tag and publish verified release candidates, and complete incomplete releases.
#
# Usage:
#   scripts/release.sh <candidates.tsv> <verification.tsv>
#
# Environment:
#   GITHUB_REPOSITORY  owner/repo that owns the tags and GitHub Releases.
#   GH_TOKEN           token used by the gh CLI (when not already authenticated).
#
# candidates.tsv is the plan file produced by scripts/plan-release.sh, oldest
# candidate first. verification.tsv maps each candidate commit SHA to its
# verification result (`success` or another status); a candidate without a
# `success` row is not tagged or released, the run continues with later
# candidates, and the script exits non-zero at the end naming every unreleased
# commit. The `verify-candidate` jobs are run by the caller workflow with
# `verify.yml` via `workflow_call`.
#
# Before processing new candidates the script checks every reachable vX.Y.Z
# tag and completes releases that are missing or still drafts: it creates the
# draft release when absent, refreshes the notes, always uploads the validated
# asset pair with `--clobber` (replacing stale bytes), verifies through the API
# that the asset set is exactly the two expected names, and publishes only
# after that. A draft carrying extra/unexpected assets fails without being
# published. A published release is left untouched (no-op), and an existing
# tag is never moved or re-created: creating a new tag uses a non-forced
# lightweight `git tag` plus a non-forced push, and refuses when the tag name
# already exists on a different commit or on the remote.
#
# For each verified candidate, in oldest-to-newest order, the next version is
# computed from the latest reachable vX.Y.Z tag at release time (0.0.0 when
# none exists) and the candidate's bump, the archive is packaged and validated
# before the tag is created, the lightweight tag is pushed, release notes are
# generated from the producing pull request (with `Breaking changes` only for
# major/*), and the draft release is created, uploaded, verified and published.
# A candidate that is an ancestor of an existing reachable release tag (a
# newer commit was already released) is skipped as obsolete and never released
# late; that is a successful skip (not an unreleased failure), keeping release
# versions in commit order. A packaging, tagging, or publication error, or a
# failed git tag/remote-tag query, stops the run with a diagnostic.

set -euo pipefail

usage() {
    echo "Usage: scripts/release.sh <candidates.tsv> <verification.tsv>"
}

fail() {
    echo "ERROR: release failed: $*" >&2
    exit 1
}

if [ "$#" -ne 2 ]; then
    usage >&2
    fail "expected 2 arguments, got $#"
fi

candidates_file="$1"
verification_file="$2"

if [ ! -f "$candidates_file" ]; then
    fail "candidates file does not exist: $candidates_file"
fi
if [ ! -f "$verification_file" ]; then
    fail "verification results file does not exist: $verification_file"
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! REPO_ROOT="$(git -C "$SCRIPT_DIR/.." rev-parse --show-toplevel 2>/dev/null)"; then
    fail "cannot locate the Git repository root from $SCRIPT_DIR"
fi

REPOSITORY="${GITHUB_REPOSITORY:-}"
if [ -z "$REPOSITORY" ]; then
    fail "GITHUB_REPOSITORY is required"
fi

if ! command -v gh >/dev/null 2>&1; then
    fail "gh CLI is not available on PATH"
fi

tmp_root="${TMPDIR:-/tmp}"
if ! WORK_DIR="$(mktemp -d "$tmp_root/fundamental-release.XXXXXX")"; then
    fail "cannot create temporary directory under $tmp_root"
fi
cleanup() {
    rm -rf -- "$WORK_DIR"
}
trap cleanup EXIT

semver_tag_re='^v[0-9]+\.[0-9]+\.[0-9]+$'
PR_JQ='.[0] // {} | [ (.head.ref // "-"), ((.number // 0) | tostring), ((.title // "-") | gsub("[\t\r\n]"; " ") | if . == "" then "-" else . end), (.html_url // "-") ] | @tsv'
RELEASE_STATE_JQ='[((.draft // false) | tostring), ((.assets // []) | map(.name) | sort | join(","))] | @tsv'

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

latest_commit() {
    local ref="$1"
    git -C "$REPO_ROOT" rev-list -n 1 "refs/tags/$ref"
}

latest_version() {
    local best_tag=""
    local best_version="0.0.0"
    local tag version merged_tags
    if ! merged_tags="$(git -C "$REPO_ROOT" tag --merged HEAD)"; then
        fail "git tag --merged HEAD failed"
    fi
    while IFS= read -r tag; do
        [ -n "$tag" ] || continue
        if [[ ! "$tag" =~ $semver_tag_re ]]; then
            continue
        fi
        version="${tag#v}"
        if [ -z "$best_tag" ] || version_gt "$version" "$best_version"; then
            best_tag="$tag"
            best_version="$version"
        fi
    done <<< "$merged_tags"
    printf '%s\n' "$best_version"
}

# Return 0 when a reachable vX.Y.Z tag points at a descendant of $1 (a newer
# commit already released); sets NEWER_TAG/NEWER_COMMIT. Excludes tags on $1.
find_newer_release_tag() {
    local sha="$1"
    local merged_tags tag tag_commit rc
    NEWER_TAG=""
    NEWER_COMMIT=""
    if ! merged_tags="$(git -C "$REPO_ROOT" tag --merged HEAD)"; then
        fail "git tag --merged HEAD failed"
    fi
    while IFS= read -r tag; do
        [ -n "$tag" ] || continue
        if [[ ! "$tag" =~ $semver_tag_re ]]; then
            continue
        fi
        if ! tag_commit="$(latest_commit "$tag")"; then
            fail "cannot resolve existing tag $tag to a commit"
        fi
        if [ "$tag_commit" = "$sha" ]; then
            continue
        fi
        if git -C "$REPO_ROOT" merge-base --is-ancestor "$sha" "$tag_commit"; then
            NEWER_TAG="$tag"
            NEWER_COMMIT="$tag_commit"
            return 0
        else
            rc=$?
            if [ "$rc" -ne 1 ]; then
                fail "failed to compare commit $sha with release tag $tag"
            fi
        fi
    done <<< "$merged_tags"
    return 1
}

lookup_pr() {
    local sha="$1"
    local line branch number title url
    if ! line="$(gh api "repos/${REPOSITORY}/commits/${sha}/pulls" --jq "$PR_JQ")"; then
        fail "failed to resolve pull request for commit $sha via commits/$sha/pulls"
    fi
    IFS=$'\t' read -r branch number title url <<< "$line"
    branch="${branch:--}"
    number="${number:-0}"
    title="${title:--}"
    url="${url:--}"
    if [ -z "$branch" ] || [ "$branch" = "-" ] || [ -z "$number" ] || [ "$number" = "0" ]; then
        branch="-"
        number="0"
        title="-"
        url="-"
    fi
    if [ -z "$title" ]; then
        title="-"
    fi
    if [ -z "$url" ]; then
        url="-"
    fi
    printf '%s\t%s\t%s\t%s\n' "$branch" "$number" "$title" "$url"
}

get_release_state() {
    local tag="$1"
    local query out line chosen draft
    # The by-tag endpoint returns 404 for draft releases, so list releases
    # (which includes drafts for tokens with write access) and match tag_name.
    query=".[] | select(.tag_name == \"${tag}\") | ${RELEASE_STATE_JQ}"
    if ! out="$(gh api --paginate "repos/${REPOSITORY}/releases?per_page=100" --jq "$query")"; then
        fail "failed to query releases for tag $tag"
    fi
    chosen=""
    while IFS= read -r line; do
        [ -n "$line" ] || continue
        draft="${line%%$'\t'*}"
        if [ -z "$chosen" ] || [ "$draft" = "false" ]; then
            chosen="$line"
        fi
        if [ "$draft" = "false" ]; then
            break
        fi
    done <<< "$out"
    if [ -z "$chosen" ]; then
        echo "missing"
        return 0
    fi
    printf '%s\n' "$chosen"
}

# Parse a state line from get_release_state into RELEASE_DRAFT/RELEASE_ASSETS.
parse_release_state() {
    local state="$1"
    if [ "$state" = "missing" ]; then
        RELEASE_DRAFT="missing"
        RELEASE_ASSETS=""
        return 0
    fi
    RELEASE_DRAFT="${state%%$'\t'*}"
    if [ "$RELEASE_DRAFT" = "$state" ]; then
        RELEASE_ASSETS=""
    else
        RELEASE_ASSETS="${state#*$'\t'}"
    fi
}

assets_exact() {
    local assets="$1"
    local has_archive=0 has_sha=0 asset count=0
    local -a asset_list=()
    ASSETS_UNEXPECTED=""
    local IFS=','
    read -r -a asset_list <<< "$assets"
    for asset in "${asset_list[@]}"; do
        [ -n "$asset" ] || continue
        count=$((count + 1))
        if [ "$asset" = "fundamental-src.tar.gz" ]; then
            has_archive=1
        elif [ "$asset" = "fundamental-src.tar.gz.sha256" ]; then
            has_sha=1
        else
            ASSETS_UNEXPECTED="${ASSETS_UNEXPECTED:+$ASSETS_UNEXPECTED, }$asset"
        fi
    done
    [ "$count" -eq 2 ] && [ "$has_archive" -eq 1 ] && [ "$has_sha" -eq 1 ]
}

prepare_assets() {
    local sha="$1" version="$2" asset_dir="$3"
    rm -rf -- "$asset_dir"
    if ! mkdir -p -- "$asset_dir"; then
        fail "cannot create asset directory: $asset_dir"
    fi
    if ! bash "$REPO_ROOT/scripts/package-release.sh" "$sha" "$version" "$asset_dir"; then
        fail "failed to package release archive for $sha version $version"
    fi
    if ! bash "$REPO_ROOT/scripts/validate-release-archive.sh" "$sha" "$version" "$asset_dir"; then
        fail "release archive validation failed for $sha version $version"
    fi
    if [ ! -f "$asset_dir/fundamental-src.tar.gz" ] || [ ! -f "$asset_dir/fundamental-src.tar.gz.sha256" ]; then
        fail "packaged release assets are missing from $asset_dir"
    fi
}

publish_release() {
    local tag="$1" version="$2" sha="$3"
    local pr_branch="$4" pr_number="$5" pr_title="$6" pr_url="$7" subject="$8"
    local asset_dir="$9"
    local notes_file="$WORK_DIR/notes-${tag}.md"
    local state draft assets

    state="$(get_release_state "$tag")"
    parse_release_state "$state"
    draft="$RELEASE_DRAFT"
    assets="$RELEASE_ASSETS"

    if [ "$draft" = "false" ]; then
        echo "Release $tag is already published; skipping"
        return 0
    fi

    if ! bash "$SCRIPT_DIR/generate-release-notes.sh" "$version" "$pr_branch" "$pr_number" "$pr_title" "$pr_url" "$subject" > "$notes_file"; then
        fail "failed to generate release notes for $tag"
    fi

    if [ "$draft" = "missing" ]; then
        if ! gh release create "$tag" --draft --title "$tag" --notes-file "$notes_file" --repo "$REPOSITORY"; then
            fail "failed to create draft release for $tag"
        fi
        echo "Created draft release $tag"
    else
        if ! gh release edit "$tag" --notes-file "$notes_file" --repo "$REPOSITORY"; then
            fail "failed to update release notes for draft release $tag"
        fi
        echo "Updated release notes for draft release $tag"
    fi

    if ! gh release upload "$tag" \
            "$asset_dir/fundamental-src.tar.gz" \
            "$asset_dir/fundamental-src.tar.gz.sha256" \
            --clobber --repo "$REPOSITORY"; then
        fail "failed to upload release assets for $tag"
    fi
    echo "Uploaded release assets for $tag"

    state="$(get_release_state "$tag")"
    parse_release_state "$state"
    draft="$RELEASE_DRAFT"
    assets="$RELEASE_ASSETS"
    if [ "$draft" = "missing" ]; then
        fail "release $tag disappeared after upload"
    fi
    if ! assets_exact "$assets"; then
        fail "release $tag must have exactly the two expected assets after upload (found: ${assets:-none}; unexpected: ${ASSETS_UNEXPECTED:-none}); not publishing"
    fi
    if [ "$draft" = "false" ]; then
        echo "Release $tag is already published; skipping publish"
        return 0
    fi

    if ! gh release edit "$tag" --draft=false --repo "$REPOSITORY"; then
        fail "failed to publish release $tag"
    fi
    echo "Published release $tag ($version) for commit $sha"

    state="$(get_release_state "$tag")"
    parse_release_state "$state"
    if [ "$RELEASE_DRAFT" != "false" ] || ! assets_exact "$RELEASE_ASSETS"; then
        fail "release $tag did not reach the published state with exactly the two expected assets (state: $state)"
    fi
}

complete_existing_releases() {
    local tag version commit subject pr_line pr_branch pr_number pr_title pr_url
    local state draft asset_dir major minor patch merged_tags
    local -a sorted_tags=()
    local tags_sorted_file="$WORK_DIR/tags-sorted.txt"
    : > "$tags_sorted_file"

    if ! merged_tags="$(git -C "$REPO_ROOT" tag --merged HEAD)"; then
        fail "git tag --merged HEAD failed"
    fi
    while IFS= read -r tag; do
        [ -n "$tag" ] || continue
        if [[ "$tag" =~ $semver_tag_re ]]; then
            version="${tag#v}"
            IFS=. read -r major minor patch <<< "$version"
            printf '%s\t%s\t%s\t%s\n' "$((10#$major))" "$((10#$minor))" "$((10#$patch))" "$tag" >> "$tags_sorted_file"
        fi
    done <<< "$merged_tags"

    while IFS=$'\t' read -r _maj _min _pat tag; do
        [ -n "$tag" ] || continue
        sorted_tags+=("$tag")
    done < <(sort -t $'\t' -k1,1n -k2,2n -k3,3n "$tags_sorted_file")

    for tag in "${sorted_tags[@]}"; do
        [ -n "$tag" ] || continue
        state="$(get_release_state "$tag")"
        parse_release_state "$state"
        draft="$RELEASE_DRAFT"
        if [ "$draft" = "false" ]; then
            echo "Existing release $tag is already published; no-op"
            continue
        fi
        if [ "$draft" = "true" ]; then
            echo "Completing draft release for existing tag $tag"
        else
            echo "Creating missing release for existing tag $tag"
        fi
        version="${tag#v}"
        if ! commit="$(latest_commit "$tag")"; then
            fail "cannot resolve existing tag $tag to a commit"
        fi
        if [ -z "$commit" ]; then
            fail "cannot resolve existing tag $tag to a commit"
        fi
        pr_line="$(lookup_pr "$commit")"
        IFS=$'\t' read -r pr_branch pr_number pr_title pr_url <<< "$pr_line"
        subject="$(git -C "$REPO_ROOT" show -s --format=%s "$commit")"
        if [ -z "$subject" ]; then
            subject="-"
        fi
        asset_dir="$WORK_DIR/assets/$tag"
        prepare_assets "$commit" "$version" "$asset_dir"
        publish_release "$tag" "$version" "$commit" \
            "$pr_branch" "$pr_number" "$pr_title" "$pr_url" "$subject" "$asset_dir"
    done
}

complete_existing_releases

declare -A verify_status=()
while IFS=$'\t' read -r v_sha v_status; do
    [ -n "$v_sha" ] || continue
    if [ -n "${v_status:-}" ]; then
        verify_status["$v_sha"]="$v_status"
    else
        verify_status["$v_sha"]="missing"
    fi
done < "$verification_file"

declare -a unreleased=()
declare -a released_tags=()
candidate_count=0

while IFS=$'\t' read -r sha bump planned_version branch number title url subject; do
    [ -n "$sha" ] || continue
    candidate_count=$((candidate_count + 1))
    if [ -z "${subject:-}" ]; then
        subject="-"
    fi
    status="${verify_status[$sha]:-missing}"
    if [ "$status" != "success" ]; then
        echo "Skipping unverified commit $sha ($subject): verification result '$status'"
        unreleased+=("$sha ($subject): verification result '$status'")
        continue
    fi

    if ! tags_at="$(git -C "$REPO_ROOT" tag --points-at "$sha")"; then
        fail "git tag --points-at $sha failed"
    fi
    existing_tag=""
    while IFS= read -r tag_at; do
        [ -n "$tag_at" ] || continue
        if [[ "$tag_at" =~ $semver_tag_re ]]; then
            existing_tag="$tag_at"
            break
        fi
    done <<< "$tags_at"

    if [ -n "$existing_tag" ]; then
        echo "Commit $sha already has release tag $existing_tag; skipping new tagging"
        if ! existing_commit="$(latest_commit "$existing_tag")"; then
            fail "cannot resolve existing tag $existing_tag to a commit"
        fi
        if [ "$existing_commit" = "$sha" ]; then
            state="$(get_release_state "$existing_tag")"
            parse_release_state "$state"
            if [ "$RELEASE_DRAFT" != "false" ]; then
                version="${existing_tag#v}"
                asset_dir="$WORK_DIR/assets/$existing_tag"
                prepare_assets "$sha" "$version" "$asset_dir"
                publish_release "$existing_tag" "$version" "$sha" \
                    "$branch" "$number" "$title" "$url" "$subject" "$asset_dir"
            fi
        fi
        continue
    fi

    if find_newer_release_tag "$sha"; then
        echo "Skipping commit $sha ($subject): newer release tag $NEWER_TAG already points at descendant commit $NEWER_COMMIT; skipped commits are not released late"
        continue
    fi

    if ! base_version="$(latest_version)"; then
        exit 1
    fi
    next_version="$(bump_version "$base_version" "$bump")"
    tag="v$next_version"

    tag_exists=0
    if git -C "$REPO_ROOT" rev-parse -q --verify "refs/tags/$tag^{commit}" >/dev/null 2>&1; then
        existing_commit="$(git -C "$REPO_ROOT" rev-parse --verify "refs/tags/$tag^{commit}")"
        if [ "$existing_commit" != "$sha" ]; then
            fail "tag $tag already exists at $existing_commit, refusing to move it to $sha"
        fi
        tag_exists=1
        echo "Tag $tag already points at $sha; reusing existing tag"
    else
        if ! remote_ref="$(git -C "$REPO_ROOT" ls-remote --tags origin "refs/tags/$tag")"; then
            fail "failed to query remote tags for $tag"
        fi
        if [ -n "$remote_ref" ]; then
            fail "tag $tag already exists on the remote, refusing to move or duplicate it"
        fi
    fi

    asset_dir="$WORK_DIR/assets/$tag"
    prepare_assets "$sha" "$next_version" "$asset_dir"

    if [ "$tag_exists" -eq 0 ]; then
        if ! git -C "$REPO_ROOT" tag "$tag" "$sha"; then
            fail "failed to create tag $tag on $sha"
        fi
        if ! git -C "$REPO_ROOT" push origin "refs/tags/$tag"; then
            git -C "$REPO_ROOT" tag -d "$tag" >/dev/null 2>&1 || true
            fail "failed to push tag $tag to origin"
        fi
    fi

    publish_release "$tag" "$next_version" "$sha" \
        "$branch" "$number" "$title" "$url" "$subject" "$asset_dir"
    released_tags+=("$tag")
done < "$candidates_file"

if [ -n "${released_tags[*]:-}" ]; then
    echo "Released tags: ${released_tags[*]}"
fi

if [ "${#unreleased[@]}" -gt 0 ]; then
    echo "ERROR: ${#unreleased[@]} commit(s) were not released:" >&2
    for entry in "${unreleased[@]}"; do
        echo "  unreleased commit $entry" >&2
    done
    exit 1
fi

if [ "$candidate_count" -eq 0 ]; then
    echo "No release candidates to process"
fi
