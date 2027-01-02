#!/bin/bash
# Self-test for scripts/release.sh with a temporary fixture repository, a bare
# local remote, and a fake `gh` CLI that keeps release state on disk.
#
# Covers failure continuation (a failed candidate gets no tag/release while
# later candidates still release and the run fails naming the unreleased
# commit), major/feature/fix branch bumps recomputed from the latest tag,
# lightweight tags on the verified commits, draft-to-published release flow
# with the exact two-asset set verified before publishing, already-tagged
# skip, tag-without-release completion, draft/partial release completion,
# stale-bytes draft re-upload, extra-asset rejection before publish, published
# no-op re-runs, refusal to move or duplicate an existing remote tag, the
# late-release ordering guard for stale all-success candidate lists, and loud
# failures for git tag and ls-remote query errors.
#
# Usage: bash ./scripts/test-release-publish.sh

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
for required in release.sh generate-release-notes.sh package-release.sh validate-release-archive.sh; do
    if [ ! -f "$SCRIPT_DIR/$required" ]; then
        echo "ERROR: required script not found next to this test: $SCRIPT_DIR/$required" >&2
        exit 1
    fi
done

tmp_root="${TMPDIR:-/tmp}"
if ! TMP_DIR="$(mktemp -d "$tmp_root/fundamental-release-publish-test.XXXXXX")"; then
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

assert_true() {
    local desc="$1"
    shift
    if "$@"; then
        pass "$desc"
    else
        fail_test "$desc"
    fi
}

FAKE_BIN="$TMP_DIR/fakebin"
mkdir -p "$FAKE_BIN"
FAKE_GH="$FAKE_BIN/gh"
cat > "$FAKE_GH" <<'FAKE_GH_EOF'
#!/bin/bash
set -euo pipefail
if [ -n "${FAKE_GH_CALLS:-}" ]; then
    printf '%s\n' "$*" >> "$FAKE_GH_CALLS"
fi
state="${FAKE_GH_DIR:?}"
gitdir="${FAKE_GH_GIT_DIR:?}"

cmd="${1:-}"
shift || true

if [ "$cmd" = "api" ]; then
    endpoint=""
    query=""
    while [ "$#" -gt 0 ]; do
        case "$1" in
            --paginate) shift ;;
            --jq) query="$2"; shift 2 ;;
            *) endpoint="$1"; shift ;;
        esac
    done
    case "$endpoint" in
        repos/*/commits/*/pulls)
            remaining="${endpoint#repos/}"
            rest="${remaining#*/commits/}"
            sha="${rest%%/*}"
            fixture="$state/pulls/$sha"
            if [ -f "$fixture" ]; then
                cat "$fixture"
            else
                printf '%s\t%s\t%s\t%s\n' "-" "0" "-" "-"
            fi
            ;;
        repos/*/releases?*|repos/*/releases)
            tag="$(printf '%s\n' "$query" | sed -n 's/.*tag_name == "\([^"]*\)".*/\1/p')"
            if [ -z "$tag" ]; then
                echo "fake gh: cannot parse release tag filter: $query" >&2
                exit 1
            fi
            dir="$state/releases/$tag"
            if [ ! -d "$dir" ]; then
                exit 0
            fi
            draft="$(cat "$dir/draft")"
            assets=""
            if [ -d "$dir/assets" ]; then
                while IFS= read -r name; do
                    [ -n "$name" ] || continue
                    if [ -z "$assets" ]; then
                        assets="$name"
                    else
                        assets="$assets,$name"
                    fi
                done < <(find "$dir/assets" -maxdepth 1 -type f -printf '%f\n' | LC_ALL=C sort)
            fi
            printf '%s\t%s\n' "$draft" "$assets"
            ;;
        *)
            echo "fake gh: unexpected api endpoint: $endpoint" >&2
            exit 1
            ;;
    esac
    exit 0
fi

if [ "$cmd" = "release" ]; then
    sub="${1:-}"
    shift || true
    case "$sub" in
        create)
            tag="${1:-}"
            shift || true
            draft="false"
            title=""
            notes=""
            repo=""
            while [ "$#" -gt 0 ]; do
                case "$1" in
                    --draft) draft="true"; shift ;;
                    --title) title="$2"; shift 2 ;;
                    --notes-file) notes="$2"; shift 2 ;;
                    --repo) repo="$2"; shift 2 ;;
                    *) echo "fake gh release create: unknown argument $1" >&2; exit 1 ;;
                esac
            done
            if [ -d "$state/releases/$tag" ]; then
                echo "fake gh: release $tag already exists" >&2
                exit 1
            fi
            if ! git -C "$gitdir" rev-parse -q --verify "refs/tags/$tag" >/dev/null; then
                echo "fake gh: cannot create release for $tag because the tag does not exist" >&2
                exit 1
            fi
            if [ "$draft" != "true" ]; then
                echo "fake gh: release create must be a draft" >&2
                exit 1
            fi
            if [ ! -f "$notes" ]; then
                echo "fake gh: notes file does not exist: $notes" >&2
                exit 1
            fi
            mkdir -p "$state/releases/$tag/assets"
            printf 'true\n' > "$state/releases/$tag/draft"
            cp -- "$notes" "$state/releases/$tag/notes.md"
            ;;
        edit)
            tag="${1:-}"
            shift || true
            notes=""
            draft_value=""
            repo=""
            while [ "$#" -gt 0 ]; do
                case "$1" in
                    --notes-file) notes="$2"; shift 2 ;;
                    --draft=*) draft_value="${1#--draft=}"; shift ;;
                    --repo) repo="$2"; shift 2 ;;
                    *) echo "fake gh release edit: unknown argument $1" >&2; exit 1 ;;
                esac
            done
            dir="$state/releases/$tag"
            if [ ! -d "$dir" ]; then
                echo "fake gh: release $tag does not exist" >&2
                exit 1
            fi
            if [ -n "$notes" ]; then
                if [ ! -f "$notes" ]; then
                    echo "fake gh: notes file does not exist: $notes" >&2
                    exit 1
                fi
                cp -- "$notes" "$dir/notes.md"
            fi
            if [ -n "$draft_value" ]; then
                if [ "$draft_value" != "false" ]; then
                    echo "fake gh: only --draft=false is supported" >&2
                    exit 1
                fi
                for asset in fundamental-src.tar.gz fundamental-src.tar.gz.sha256; do
                    if [ ! -f "$dir/assets/$asset" ]; then
                        echo "fake gh: cannot publish $tag without asset $asset" >&2
                        exit 1
                    fi
                done
                if [ ! -s "$dir/notes.md" ]; then
                    echo "fake gh: cannot publish $tag without generated notes" >&2
                    exit 1
                fi
                printf 'false\n' > "$dir/draft"
            fi
            ;;
        upload)
            tag="${1:-}"
            shift || true
            clobber=0
            repo=""
            files=()
            while [ "$#" -gt 0 ]; do
                case "$1" in
                    --clobber) clobber=1; shift ;;
                    --repo) repo="$2"; shift 2 ;;
                    *) files+=("$1"); shift ;;
                esac
            done
            dir="$state/releases/$tag"
            if [ ! -d "$dir" ]; then
                echo "fake gh: release $tag does not exist" >&2
                exit 1
            fi
            if [ "$(cat "$dir/draft")" != "true" ]; then
                echo "fake gh: release $tag is not a draft" >&2
                exit 1
            fi
            for file in "${files[@]}"; do
                if [ ! -f "$file" ]; then
                    echo "fake gh: asset file does not exist: $file" >&2
                    exit 1
                fi
                base="$(basename -- "$file")"
                if [ -f "$dir/assets/$base" ] && [ "$clobber" -ne 1 ]; then
                    echo "fake gh: asset $base already exists and --clobber was not passed" >&2
                    exit 1
                fi
                cp -- "$file" "$dir/assets/$base"
            done
            ;;
        *)
            echo "fake gh: unexpected release subcommand: $sub" >&2
            exit 1
            ;;
    esac
    exit 0
fi

echo "fake gh: unexpected command: $cmd" >&2
exit 1
FAKE_GH_EOF
chmod +x "$FAKE_GH"

FAKE_GH_DIR="$TMP_DIR/fake-gh-state"
mkdir -p "$FAKE_GH_DIR/pulls" "$FAKE_GH_DIR/releases"

REPO="$TMP_DIR/fixture repo"
REMOTE="$TMP_DIR/remote.git"
mkdir -p "$REPO/scripts" "$REPO/arch" "$REPO/include" "$REPO/src" "$REPO/.opencode/skills"
cp -- "$SCRIPT_DIR/release.sh" "$REPO/scripts/release.sh"
cp -- "$SCRIPT_DIR/generate-release-notes.sh" "$REPO/scripts/generate-release-notes.sh"
cp -- "$SCRIPT_DIR/package-release.sh" "$REPO/scripts/package-release.sh"
cp -- "$SCRIPT_DIR/validate-release-archive.sh" "$REPO/scripts/validate-release-archive.sh"
printf 'int arch_symbol(void) { return 0; }\n' > "$REPO/arch/a.c"
printf 'int include_value = 1;\n' > "$REPO/include/a.h"
printf 'int main(void) { return 0; }\n' > "$REPO/src/main.c"
printf 'skill\n' > "$REPO/.opencode/skills/skill.md"
printf 'fixture readme\n' > "$REPO/README.md"
printf 'fixture license\n' > "$REPO/LICENSE"
printf '*.sh text eol=lf\n' > "$REPO/.gitattributes"

git -C "$REPO" init -q -b main
git -C "$REPO" config user.name "Release Publish Test"
git -C "$REPO" config user.email "release-publish-test@example.invalid"
git -C "$REPO" config core.autocrlf false
git -C "$REPO" config commit.gpgsign false
git -C "$REPO" add -- .gitattributes README.md LICENSE arch include src .opencode/skills
git -C "$REPO" commit -q -m "base release"
git -C "$REPO" tag v0.3.0
BASE_SHA="$(git -C "$REPO" rev-parse HEAD)"

git init --bare -q "$REMOTE"
git -C "$REPO" remote add origin "$REMOTE"
git -C "$REPO" push -q origin main --tags

commit_change() {
    local message="$1" content="$2"
    printf '%s\n' "$content" >> "$REPO/src/main.c"
    git -C "$REPO" add -- src/main.c
    git -C "$REPO" commit -q -m "$message"
    git -C "$REPO" rev-parse HEAD
}

set_pr() {
    local sha="$1" branch="$2" number="$3" title="$4" url="$5"
    printf '%s\t%s\t%s\t%s\n' "$branch" "$number" "$title" "$url" > "$FAKE_GH_DIR/pulls/$sha"
}

seed_release() {
    local tag="$1" draft="$2"
    mkdir -p "$FAKE_GH_DIR/releases/$tag/assets"
    printf '%s\n' "$draft" > "$FAKE_GH_DIR/releases/$tag/draft"
    printf 'seed notes for %s\n' "$tag" > "$FAKE_GH_DIR/releases/$tag/notes.md"
}

# Base tag v0.3.0 already has a published legacy release (no assets).
seed_release v0.3.0 false

SHA_A="$(commit_change "Add feature" "feature change")"
set_pr "$SHA_A" "feature/add-feature" 50 "Add feature" "https://example.test/pull/50"
SHA_B="$(commit_change "Break API" "breaking change")"
set_pr "$SHA_B" "major/break-api" 51 "Break API" "https://example.test/pull/51"
SHA_C="$(commit_change "Fix follow-up" "fix change")"
set_pr "$SHA_C" "fix/follow-up" 52 "Fix follow-up" "https://example.test/pull/52"
SHA_D="$(commit_change "Break API again" "second breaking change")"
set_pr "$SHA_D" "major/break-api-again" 53 "Break API again" "https://example.test/pull/53"

CANDIDATES="$TMP_DIR/candidates.tsv"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$SHA_A" minor 0.4.0 feature/add-feature 50 "Add feature" "https://example.test/pull/50" "Add feature" > "$CANDIDATES"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$SHA_B" major 1.0.0 major/break-api 51 "Break API" "https://example.test/pull/51" "Break API" >> "$CANDIDATES"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$SHA_C" patch 1.0.1 fix/follow-up 52 "Fix follow-up" "https://example.test/pull/52" "Fix follow-up" >> "$CANDIDATES"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$SHA_D" major 2.0.0 major/break-api-again 53 "Break API again" "https://example.test/pull/53" "Break API again" >> "$CANDIDATES"

VERIFICATION="$TMP_DIR/verification.tsv"
printf '%s\t%s\n' "$SHA_A" success > "$VERIFICATION"
printf '%s\t%s\n' "$SHA_B" failure >> "$VERIFICATION"
printf '%s\t%s\n' "$SHA_C" success >> "$VERIFICATION"
printf '%s\t%s\n' "$SHA_D" success >> "$VERIFICATION"

CALLS="$TMP_DIR/calls.log"
: > "$CALLS"
RUN_OUT="$TMP_DIR/run1.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$CANDIDATES" "$VERIFICATION" > "$RUN_OUT" 2>&1; then
    fail_test "release run with a failed candidate must exit non-zero"
else
    pass "release run with a failed candidate exits non-zero"
fi

assert_true "failed run output names the unreleased commit and result" \
    bash -c 'grep -q "unreleased commit $1" "$2" && grep -q "verification result '\''failure'\''" "$2"' _ "$SHA_B" "$RUN_OUT"

assert_true "tags are created oldest-to-newest skipping the failed candidate" \
    test "$(git -C "$REPO" tag --list 'v*' --sort=version:refname | tr '\n' ' ')" = "v0.3.0 v0.4.0 v0.4.1 v1.0.0 "
assert_true "verified tags point directly at their commits" \
    bash -c 'test "$(git -C "$1" rev-list -n 1 refs/tags/v0.4.0)" = "$2" && test "$(git -C "$1" rev-list -n 1 refs/tags/v0.4.1)" = "$3" && test "$(git -C "$1" rev-list -n 1 refs/tags/v1.0.0)" = "$4"' _ "$REPO" "$SHA_A" "$SHA_C" "$SHA_D"
assert_true "failed commit B has no tag" \
    test -z "$(git -C "$REPO" tag --points-at "$SHA_B")"
assert_true "tags are lightweight commit refs (no tag objects)" \
    bash -c 'test "$(git -C "$1" cat-file -t refs/tags/v0.4.0)" = commit && test "$(git -C "$1" cat-file -t refs/tags/v1.0.0)" = commit' _ "$REPO"
assert_true "remote tags match local verified tags on the same commits" \
    bash -c 'test "$(git --git-dir="$1" rev-parse refs/tags/v0.4.0)" = "$2" && test "$(git --git-dir="$1" rev-parse refs/tags/v0.4.1)" = "$3" && test "$(git --git-dir="$1" rev-parse refs/tags/v1.0.0)" = "$4"' _ "$REMOTE" "$SHA_A" "$SHA_C" "$SHA_D"

assert_true "base published release was left as a no-op without assets packaging" \
    bash -c 'test "$(cat "$1/releases/v0.3.0/draft")" = false && test "$(cat "$1/releases/v0.3.0/notes.md")" = "seed notes for v0.3.0"' _ "$FAKE_GH_DIR"
assert_true "releases v0.4.0, v0.4.1 and v1.0.0 are published with both assets" \
    bash -c 'for t in v0.4.0 v0.4.1 v1.0.0; do test "$(cat "$1/releases/$t/draft")" = false && test -f "$1/releases/$t/assets/fundamental-src.tar.gz" && test -f "$1/releases/$t/assets/fundamental-src.tar.gz.sha256" || exit 1; done' _ "$FAKE_GH_DIR"
assert_true "published release assets have valid checksum manifests" \
    bash -c 'for t in v0.4.0 v0.4.1 v1.0.0; do (cd "$1/releases/$t/assets" && sha256sum -c fundamental-src.tar.gz.sha256 >/dev/null) || exit 1; done' _ "$FAKE_GH_DIR"
assert_true "no release was created for the failed commit" \
    bash -c 'test "$(find "$1/releases" -mindepth 1 -maxdepth 1 -type d | wc -l)" -eq 4' _ "$FAKE_GH_DIR"
assert_true "v0.4.0 notes contain PR #50 title/link and no Breaking changes section" \
    bash -c 'grep -q "Add feature" "$1/releases/v0.4.0/notes.md" && grep -q "#50" "$1/releases/v0.4.0/notes.md" && grep -q "https://example.test/pull/50" "$1/releases/v0.4.0/notes.md" && ! grep -q "Breaking changes" "$1/releases/v0.4.0/notes.md"' _ "$FAKE_GH_DIR"
assert_true "v1.0.0 major notes contain PR #53 and a Breaking changes section naming it" \
    bash -c 'grep -q "Break API again" "$1/releases/v1.0.0/notes.md" && grep -q "#53" "$1/releases/v1.0.0/notes.md" && grep -q "https://example.test/pull/53" "$1/releases/v1.0.0/notes.md" && awk "BEGIN{ok=0} /^## Breaking changes\$/{s=1;next} s && /PR #53/{ok=1} END{exit !ok}" "$1/releases/v1.0.0/notes.md"' _ "$FAKE_GH_DIR"
assert_true "v0.4.1 notes come from PR #52 only" \
    bash -c 'grep -q "Fix follow-up" "$1/releases/v0.4.1/notes.md" && ! grep -qE "#50|#51|#53" "$1/releases/v0.4.1/notes.md"' _ "$FAKE_GH_DIR"

# --- Stale candidate list must not release older B after newer C/D ------
STALE_VERIFICATION="$TMP_DIR/stale-verification.tsv"
printf '%s\t%s\n' "$SHA_A" success > "$STALE_VERIFICATION"
printf '%s\t%s\n' "$SHA_B" success >> "$STALE_VERIFICATION"
printf '%s\t%s\n' "$SHA_C" success >> "$STALE_VERIFICATION"
printf '%s\t%s\n' "$SHA_D" success >> "$STALE_VERIFICATION"
: > "$CALLS"
STALE_OUT="$TMP_DIR/stale-candidates.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$CANDIDATES" "$STALE_VERIFICATION" > "$STALE_OUT" 2>&1; then
    pass "stale all-success candidate run succeeds with a late-release skip"
else
    fail_test "stale all-success candidate run succeeds with a late-release skip: $(cat "$STALE_OUT")"
fi
assert_true "stale candidate B is skipped because a newer release tag exists" \
    bash -c 'grep -q "Skipping commit $1" "$2" && grep -q "newer release tag v0.4.1 already points at descendant commit" "$2" && grep -q "not released late" "$2"' _ "$SHA_B" "$STALE_OUT"
assert_true "stale candidate run creates no late tag or release" \
    bash -c 'test "$(git -C "$1" tag --list "v*" | wc -l)" -eq 4 && test "$(git -C "$1" tag --list "v2.0.0" | wc -l)" -eq 0 && test -z "$(git -C "$1" tag --points-at "$2")" && test "$(find "$3/releases" -mindepth 1 -maxdepth 1 -type d | wc -l)" -eq 4 && test ! -e "$3/releases/v2.0.0"' _ "$REPO" "$SHA_B" "$FAKE_GH_DIR"

# --- Already-tagged commit is skipped for new tagging --------------------
EMPTY_CANDIDATES="$TMP_DIR/empty-candidates.tsv"
EMPTY_VERIFICATION="$TMP_DIR/empty-verification.tsv"
: > "$EMPTY_CANDIDATES"
: > "$EMPTY_VERIFICATION"

TAG_CANDIDATE="$TMP_DIR/tagged-candidate.tsv"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$SHA_A" minor 0.4.0 feature/add-feature 50 "Add feature" "https://example.test/pull/50" "Add feature" > "$TAG_CANDIDATE"
TAG_VERIFICATION="$TMP_DIR/tagged-verification.tsv"
printf '%s\t%s\n' "$SHA_A" success > "$TAG_VERIFICATION"
: > "$CALLS"
TAG_OUT="$TMP_DIR/tag-skip.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$TAG_CANDIDATE" "$TAG_VERIFICATION" > "$TAG_OUT" 2>&1; then
    pass "already-tagged candidate run succeeds"
else
    fail_test "already-tagged candidate run succeeds: $(cat "$TAG_OUT")"
fi
assert_true "already-tagged skip logs the existing tag" \
    grep -q "already has release tag v0.4.0" "$TAG_OUT"
assert_true "already-tagged skip creates no new tag or release and calls no release mutation" \
    bash -c 'test "$(git -C "$1" tag --list "v*" | wc -l)" -eq 4 && test "$(find "$2/releases" -mindepth 1 -maxdepth 1 -type d | wc -l)" -eq 4 && ! grep -q "^release create\|^release edit\|^release upload" "$3"' _ "$REPO" "$FAKE_GH_DIR" "$CALLS"

# --- Tag without release is completed idempotently -----------------------
rm -rf -- "$FAKE_GH_DIR/releases/v0.4.0"
: > "$CALLS"
TAG_WITHOUT_OUT="$TMP_DIR/tag-without-release.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$EMPTY_CANDIDATES" "$EMPTY_VERIFICATION" > "$TAG_WITHOUT_OUT" 2>&1; then
    pass "tag-without-release re-run succeeds"
else
    fail_test "tag-without-release re-run succeeds: $(cat "$TAG_WITHOUT_OUT")"
fi
assert_true "tag-without-release creates one published release with both assets" \
    bash -c 'test "$(cat "$1/releases/v0.4.0/draft")" = false && test -f "$1/releases/v0.4.0/assets/fundamental-src.tar.gz" && test -f "$1/releases/v0.4.0/assets/fundamental-src.tar.gz.sha256" && (cd "$1/releases/v0.4.0/assets" && sha256sum -c fundamental-src.tar.gz.sha256 >/dev/null)' _ "$FAKE_GH_DIR"
assert_true "tag-without-release regenerates notes from the producing PR" \
    bash -c 'grep -q "Add feature" "$1/releases/v0.4.0/notes.md" && grep -q "#50" "$1/releases/v0.4.0/notes.md" && grep -q "https://example.test/pull/50" "$1/releases/v0.4.0/notes.md"' _ "$FAKE_GH_DIR"
assert_true "tag-without-release does not create a duplicate tag or release" \
    bash -c 'test "$(git -C "$1" tag --list "v*" | wc -l)" -eq 4 && test "$(git -C "$1" rev-list -n 1 refs/tags/v0.4.0)" = "$2" && test "$(find "$3/releases" -mindepth 1 -maxdepth 1 -type d | wc -l)" -eq 4' _ "$REPO" "$SHA_A" "$FAKE_GH_DIR"

# --- Draft/partial release is completed and published idempotently -------
printf 'true\n' > "$FAKE_GH_DIR/releases/v0.4.1/draft"
rm -f -- "$FAKE_GH_DIR/releases/v0.4.1/assets/fundamental-src.tar.gz.sha256"
printf 'stale archive\n' > "$FAKE_GH_DIR/releases/v0.4.1/assets/fundamental-src.tar.gz"
printf 'stale notes\n' > "$FAKE_GH_DIR/releases/v0.4.1/notes.md"
: > "$CALLS"
PARTIAL_OUT="$TMP_DIR/partial-release.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$EMPTY_CANDIDATES" "$EMPTY_VERIFICATION" > "$PARTIAL_OUT" 2>&1; then
    pass "draft/partial release re-run succeeds"
else
    fail_test "draft/partial release re-run succeeds: $(cat "$PARTIAL_OUT")"
fi
assert_true "draft/partial release uploads missing assets with clobber and publishes" \
    bash -c 'test "$(cat "$1/releases/v0.4.1/draft")" = false && test -f "$1/releases/v0.4.1/assets/fundamental-src.tar.gz" && test -f "$1/releases/v0.4.1/assets/fundamental-src.tar.gz.sha256" && (cd "$1/releases/v0.4.1/assets" && sha256sum -c fundamental-src.tar.gz.sha256 >/dev/null) && grep -q "release upload v0.4.1" "$2"' _ "$FAKE_GH_DIR" "$CALLS"
assert_true "draft/partial release regenerates notes and does not duplicate tag/release" \
    bash -c 'grep -q "Fix follow-up" "$1/releases/v0.4.1/notes.md" && grep -q "#52" "$1/releases/v0.4.1/notes.md" && test "$(git -C "$2" rev-list -n 1 refs/tags/v0.4.1)" = "$3" && test "$(find "$1/releases" -mindepth 1 -maxdepth 1 -type d | wc -l)" -eq 4' _ "$FAKE_GH_DIR" "$REPO" "$SHA_C"

# --- Draft with both asset names but stale bytes is re-uploaded ----------
printf 'true\n' > "$FAKE_GH_DIR/releases/v0.4.0/draft"
printf 'STALE ARCHIVE BYTES\n' > "$FAKE_GH_DIR/releases/v0.4.0/assets/fundamental-src.tar.gz"
printf 'STALE SHA\n' > "$FAKE_GH_DIR/releases/v0.4.0/assets/fundamental-src.tar.gz.sha256"
printf 'stale notes\n' > "$FAKE_GH_DIR/releases/v0.4.0/notes.md"
: > "$CALLS"
STALE_DRAFT_OUT="$TMP_DIR/stale-draft.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$EMPTY_CANDIDATES" "$EMPTY_VERIFICATION" > "$STALE_DRAFT_OUT" 2>&1; then
    pass "draft with both names but stale bytes is re-uploaded and published"
else
    fail_test "draft with both names but stale bytes is re-uploaded and published: $(cat "$STALE_DRAFT_OUT")"
fi
assert_true "stale-bytes draft always re-uploads both assets with clobber" \
    grep -q "release upload v0.4.0 .*--clobber" "$CALLS"
assert_true "stale-bytes draft has valid replaced assets, refreshed notes and is published" \
    bash -c 'test "$(cat "$1/releases/v0.4.0/draft")" = false && (cd "$1/releases/v0.4.0/assets" && sha256sum -c fundamental-src.tar.gz.sha256 >/dev/null && gzip -t fundamental-src.tar.gz) && ! grep -q "STALE ARCHIVE BYTES" "$1/releases/v0.4.0/assets/fundamental-src.tar.gz" && grep -q "Add feature" "$1/releases/v0.4.0/notes.md" && ! grep -q "stale notes" "$1/releases/v0.4.0/notes.md"' _ "$FAKE_GH_DIR"

# --- Draft with an extra unexpected asset is rejected before publish -------
printf 'true\n' > "$FAKE_GH_DIR/releases/v1.0.0/draft"
printf 'STALE ARCHIVE BYTES\n' > "$FAKE_GH_DIR/releases/v1.0.0/assets/fundamental-src.tar.gz"
printf 'STALE SHA\n' > "$FAKE_GH_DIR/releases/v1.0.0/assets/fundamental-src.tar.gz.sha256"
printf 'extra\n' > "$FAKE_GH_DIR/releases/v1.0.0/assets/extra.txt"
printf 'stale notes\n' > "$FAKE_GH_DIR/releases/v1.0.0/notes.md"
: > "$CALLS"
EXTRA_OUT="$TMP_DIR/extra-asset.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$EMPTY_CANDIDATES" "$EMPTY_VERIFICATION" > "$EXTRA_OUT" 2>&1; then
    fail_test "draft with an extra unexpected asset must fail before publish (got success): $(cat "$EXTRA_OUT")"
else
    pass "draft with an extra unexpected asset fails before publish"
fi
assert_true "extra-asset failure names the unexpected asset and does not publish" \
    bash -c 'grep -q "extra.txt" "$1" && grep -q "not publishing" "$1" && test "$(cat "$2/releases/v1.0.0/draft")" = true && test -f "$2/releases/v1.0.0/assets/extra.txt"' _ "$EXTRA_OUT" "$FAKE_GH_DIR"
rm -f -- "$FAKE_GH_DIR/releases/v1.0.0/assets/extra.txt"
: > "$CALLS"
EXTRA_RECOVER_OUT="$TMP_DIR/extra-asset-recover.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$EMPTY_CANDIDATES" "$EMPTY_VERIFICATION" > "$EXTRA_RECOVER_OUT" 2>&1; then
    pass "draft publishes after the extra asset is removed"
else
    fail_test "draft publishes after the extra asset is removed: $(cat "$EXTRA_RECOVER_OUT")"
fi
assert_true "recovered v1.0.0 draft has exactly two valid assets and refreshed notes" \
    bash -c 'test "$(cat "$1/releases/v1.0.0/draft")" = false && test "$(find "$1/releases/v1.0.0/assets" -maxdepth 1 -type f | wc -l)" -eq 2 && (cd "$1/releases/v1.0.0/assets" && sha256sum -c fundamental-src.tar.gz.sha256 >/dev/null && gzip -t fundamental-src.tar.gz) && grep -q "Break API again" "$1/releases/v1.0.0/notes.md" && grep -q "release upload v1.0.0" "$2"' _ "$FAKE_GH_DIR" "$CALLS"

# --- Published complete releases are a no-op ------------------------------
: > "$CALLS"
NOOP_OUT="$TMP_DIR/noop.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$EMPTY_CANDIDATES" "$EMPTY_VERIFICATION" > "$NOOP_OUT" 2>&1; then
    pass "published-release re-run succeeds"
else
    fail_test "published-release re-run succeeds: $(cat "$NOOP_OUT")"
fi
assert_true "published-release re-run makes no release mutations and no new tags" \
    bash -c 'test "$(git -C "$1" tag --list "v*" | wc -l)" -eq 4 && test "$(find "$2/releases" -mindepth 1 -maxdepth 1 -type d | wc -l)" -eq 4 && ! grep -q "^release " "$3"' _ "$REPO" "$FAKE_GH_DIR" "$CALLS"

# --- git tag enumeration / ls-remote failures fail loudly -----------------
REAL_GIT="$(command -v git)"
FAIL_MERGED_BIN="$TMP_DIR/fail-merged-git-bin"
mkdir -p "$FAIL_MERGED_BIN"
cat > "$FAIL_MERGED_BIN/git" <<FAIL_MERGED_EOF
#!/bin/bash
for arg in "\$@"; do
    if [ "\$arg" = "--merged" ]; then
        echo "fake git: tag --merged refused" >&2
        exit 128
    fi
done
exec "$REAL_GIT" "\$@"
FAIL_MERGED_EOF
chmod +x "$FAIL_MERGED_BIN/git"
FAIL_MERGED_OUT="$TMP_DIR/fail-merged.out"
if PATH="$FAIL_MERGED_BIN:$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$EMPTY_CANDIDATES" "$EMPTY_VERIFICATION" > "$FAIL_MERGED_OUT" 2>&1; then
    fail_test "release fails loudly when git tag --merged fails (got success): $(cat "$FAIL_MERGED_OUT")"
else
    pass "release fails loudly when git tag --merged fails"
fi
assert_true "tag enumeration failure names the failed query and does not fall back to 0.0.0" \
    bash -c 'grep -q "git tag --merged HEAD failed" "$1" && test "$(git -C "$2" tag --list "v*" | wc -l)" -eq 4 && test "$(find "$3/releases" -mindepth 1 -maxdepth 1 -type d | wc -l)" -eq 4' _ "$FAIL_MERGED_OUT" "$REPO" "$FAKE_GH_DIR"

SHA_F="$(commit_change "Fix before ls-remote failure" "fix before ls-remote failure")"
set_pr "$SHA_F" "fix/lsremote" 55 "Fix ls-remote" "https://example.test/pull/55"
LSREMOTE_CANDIDATES="$TMP_DIR/lsremote-candidates.tsv"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$SHA_F" patch 1.0.1 fix/lsremote 55 "Fix ls-remote" "https://example.test/pull/55" "Fix ls-remote" > "$LSREMOTE_CANDIDATES"
LSREMOTE_VERIFICATION="$TMP_DIR/lsremote-verification.tsv"
printf '%s\t%s\n' "$SHA_F" success > "$LSREMOTE_VERIFICATION"
FAIL_LSREMOTE_BIN="$TMP_DIR/fail-lsremote-git-bin"
mkdir -p "$FAIL_LSREMOTE_BIN"
cat > "$FAIL_LSREMOTE_BIN/git" <<FAIL_LSREMOTE_EOF
#!/bin/bash
for arg in "\$@"; do
    if [ "\$arg" = "ls-remote" ]; then
        echo "fake git: ls-remote refused" >&2
        exit 128
    fi
done
exec "$REAL_GIT" "\$@"
FAIL_LSREMOTE_EOF
chmod +x "$FAIL_LSREMOTE_BIN/git"
FAIL_LSREMOTE_OUT="$TMP_DIR/fail-lsremote.out"
if PATH="$FAIL_LSREMOTE_BIN:$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$LSREMOTE_CANDIDATES" "$LSREMOTE_VERIFICATION" > "$FAIL_LSREMOTE_OUT" 2>&1; then
    fail_test "release fails loudly when git ls-remote fails (got success): $(cat "$FAIL_LSREMOTE_OUT")"
else
    pass "release fails loudly when git ls-remote fails"
fi
assert_true "ls-remote failure names the failed query and creates no tag or release" \
    bash -c 'grep -q "failed to query remote tags for v1.0.1" "$1" && ! git -C "$2" rev-parse -q --verify refs/tags/v1.0.1 >/dev/null && test -z "$(git --git-dir="$3" show-ref refs/tags/v1.0.1 2>/dev/null || true)" && test ! -e "$4/releases/v1.0.1" && test "$(git -C "$2" tag --list "v*" | wc -l)" -eq 4' _ "$FAIL_LSREMOTE_OUT" "$REPO" "$REMOTE" "$FAKE_GH_DIR"

# --- Existing remote tag is never moved or duplicated ---------------------
git -C "$REMOTE" update-ref refs/tags/v1.0.1 "$BASE_SHA"
SHA_E="$(commit_change "Fix after remote tag" "fix after remote tag")"
set_pr "$SHA_E" "fix/conflict" 54 "Fix conflict" "https://example.test/pull/54"
CONFLICT_CANDIDATES="$TMP_DIR/conflict-candidates.tsv"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$SHA_E" patch 1.0.1 fix/conflict 54 "Fix conflict" "https://example.test/pull/54" "Fix conflict" > "$CONFLICT_CANDIDATES"
CONFLICT_VERIFICATION="$TMP_DIR/conflict-verification.tsv"
printf '%s\t%s\n' "$SHA_E" success > "$CONFLICT_VERIFICATION"
: > "$CALLS"
CONFLICT_OUT="$TMP_DIR/conflict.out"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" FAKE_GH_CALLS="$CALLS" \
        FAKE_GH_GIT_DIR="$REPO" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO/scripts/release.sh" "$CONFLICT_CANDIDATES" "$CONFLICT_VERIFICATION" > "$CONFLICT_OUT" 2>&1; then
    fail_test "existing remote tag conflict must fail (got success): $(cat "$CONFLICT_OUT")"
else
    pass "existing remote tag conflict fails"
fi
assert_true "existing remote tag conflict names the refusal" \
    grep -q "already exists on the remote, refusing to move or duplicate it" "$CONFLICT_OUT"
assert_true "existing remote tag was not moved and no local tag/release was created" \
    bash -c 'test "$(git --git-dir="$1" rev-parse refs/tags/v1.0.1)" = "$2" && ! git -C "$3" rev-parse -q --verify refs/tags/v1.0.1 >/dev/null && test ! -e "$4/releases/v1.0.1"' _ "$REMOTE" "$BASE_SHA" "$REPO" "$FAKE_GH_DIR"

echo "Release publish self-test: $PASS_COUNT passed, $FAIL_COUNT failed"
if [ "$FAIL_COUNT" -ne 0 ]; then
    exit 1
fi
exit 0
