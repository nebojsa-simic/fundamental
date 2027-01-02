#!/bin/bash
# Self-test for release planning, release notes and verification collection.
#
# Exercises scripts/plan-release.sh, scripts/generate-release-notes.sh and
# scripts/collect-release-verification.sh with temporary fixture git
# repositories and a fake `gh` executable on PATH, so no network access or
# Git hosting is needed. Assertions print PASS or FAIL; the script exits
# non-zero if any assertion fails and removes its temporary directory on exit.
#
# Usage: bash ./scripts/test-release-plan.sh

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PLAN_SCRIPT="$SCRIPT_DIR/plan-release.sh"
NOTES_SCRIPT="$SCRIPT_DIR/generate-release-notes.sh"
COLLECT_SCRIPT="$SCRIPT_DIR/collect-release-verification.sh"

for required in "$PLAN_SCRIPT" "$NOTES_SCRIPT" "$COLLECT_SCRIPT"; do
    if [ ! -f "$required" ]; then
        echo "ERROR: required script not found next to this test: $required" >&2
        exit 1
    fi
done

tmp_root="${TMPDIR:-/tmp}"
if ! TMP_DIR="$(mktemp -d "$tmp_root/fundamental-release-plan-test.XXXXXX")"; then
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
    local desc="$1" expected="$2"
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

FAKE_BIN="$TMP_DIR/fakebin"
mkdir -p "$FAKE_BIN"
FAKE_GH="$FAKE_BIN/gh"
cat > "$FAKE_GH" <<'FAKE_GH_EOF'
#!/bin/bash
set -euo pipefail
if [ -n "${FAKE_GH_CALLS:-}" ]; then
    printf '%s\n' "$*" >> "$FAKE_GH_CALLS"
fi
if [ "${1:-}" != "api" ]; then
    echo "fake gh: unsupported command: $*" >&2
    exit 1
fi
endpoint="${2:-}"
case "$endpoint" in
    repos/*/commits/*/pulls)
        remaining="${endpoint#repos/}"
        rest="${remaining#*/commits/}"
        sha="${rest%%/*}"
        if [ -n "${FAKE_GH_FAIL_SHA:-}" ] && [ "$sha" = "$FAKE_GH_FAIL_SHA" ]; then
            echo "fake gh: simulated API failure for committed $sha" >&2
            exit 1
        fi
        fixture="${FAKE_GH_DIR:-}/pulls/$sha"
        if [ -f "$fixture" ]; then
            cat "$fixture"
        else
            printf '%s\t%s\t%s\t%s\n' "-" "0" "-" "-"
        fi
        ;;
    *)
        echo "fake gh: unexpected endpoint: $endpoint" >&2
        exit 1
        ;;
esac
FAKE_GH_EOF
chmod +x "$FAKE_GH"

FAKE_GH_DIR="$TMP_DIR/fake-gh"
mkdir -p "$FAKE_GH_DIR/pulls"

new_repo() {
    local name="$1"
    local repo="$TMP_DIR/$name"
    mkdir -p "$repo/scripts"
    cp -- "$PLAN_SCRIPT" "$repo/scripts/plan-release.sh"
    cp -- "$NOTES_SCRIPT" "$repo/scripts/generate-release-notes.sh"
    cp -- "$COLLECT_SCRIPT" "$repo/scripts/collect-release-verification.sh"
    printf '*.sh text eol=lf\n' > "$repo/.gitattributes"
    git -C "$repo" init -q -b main
    git -C "$repo" config user.name "Release Plan Test"
    git -C "$repo" config user.email "release-plan-test@example.invalid"
    git -C "$repo" config core.autocrlf false
    git -C "$repo" config commit.gpgsign false
    printf 'base\n' > "$repo/base.txt"
    git -C "$repo" add -- .gitattributes base.txt scripts
    git -C "$repo" commit -q -m "base commit"
    printf '%s\n' "$repo"
}

commit_change() {
    local repo="$1" message="$2" file="$3" content="$4"
    printf '%s\n' "$content" >> "$repo/$file"
    git -C "$repo" add -- "$file"
    git -C "$repo" commit -q -m "$message"
    git -C "$repo" rev-parse HEAD
}

PR_HOOKS="$TMP_DIR/pr-hooks"
mkdir -p "$PR_HOOKS"
set_pr() {
    local sha="$1" branch="$2" number="$3" title="$4" url="$5"
    printf '%s\t%s\t%s\t%s\n' "$branch" "$number" "$title" "$url" > "$FAKE_GH_DIR/pulls/$sha"
}

# --- 4.1: single PR, feature branch, existing v0.3.0 base ----------------
REPO_A="$(new_repo single-pr)"
git -C "$REPO_A" tag v0.3.0
A_SHA="$(commit_change "$REPO_A" "Merge pull request #59 from example/feature/release-archive" file.txt "change one")"
set_pr "$A_SHA" "feature/release-archive" 59 "Add release archive packaging, validation and CI check" "https://github.com/example/repo/pull/59"

PLAN_A="$TMP_DIR/plan-a"
CALLS_A="$TMP_DIR/calls-a.txt"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_CALLS="$CALLS_A" FAKE_GH_DIR="$FAKE_GH_DIR" \
        GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO_A/scripts/plan-release.sh" "$PLAN_A" > "$TMP_DIR/plan-a.out" 2>&1; then
    pass "plan succeeds for a single feature PR after v0.3.0"
else
    fail_test "plan succeeds for a single feature PR after v0.3.0: $(cat "$TMP_DIR/plan-a.out")"
fi

assert_true "base tag is v0.3.0 and base version is 0.3.0" \
    test "$(cat "$PLAN_A/base.tsv")" = "$(printf 'v0.3.0\t0.3.0')"
assert_true "single PR candidate row has minor bump and version 0.4.0" \
    test "$(cat "$PLAN_A/candidates.tsv")" = \
    "$(printf '%s\tminor\t0.4.0\tfeature/release-archive\t59\tAdd release archive packaging, validation and CI check\thttps://github.com/example/repo/pull/59\tMerge pull request #59 from example/feature/release-archive' "$A_SHA")"
assert_true "matrix.json lists the single candidate SHA" \
    test "$(cat "$PLAN_A/matrix.json")" = "$(printf '["%s"]' "$A_SHA")"
assert_true "skipped.tsv is empty when every commit is a candidate" \
    test ! -s "$PLAN_A/skipped.tsv"
assert_true "PR lookup uses commits/{sha}/pulls endpoint" \
    grep -q "api repos/fixture/repo/commits/$A_SHA/pulls" "$CALLS_A"

# --- 4.1: several commits, branch variants, skip marker, no-PR -----------
REPO_B="$(new_repo multi)"
git -C "$REPO_B" tag v0.3.0
M1="$(commit_change "$REPO_B" "Remove legacy API" file.txt "m1")"
set_pr "$M1" "major/drop-legacy" 101 "Remove legacy API" "https://github.com/example/repo/pull/101"
F1="$(commit_change "$REPO_B" "Add new feature" file.txt "f1")"
set_pr "$F1" "feature/new-feature" 102 "Add new feature" "https://github.com/example/repo/pull/102"
X1="$(commit_change "$REPO_B" "Fix bug" file.txt "x1")"
set_pr "$X1" "fix/bug" 103 "Fix bug" "https://github.com/example/repo/pull/103"
D1="$(commit_change "$REPO_B" "Update docs" file.txt "d1")"
set_pr "$D1" "doc/update-docs" 104 "Update docs" "https://github.com/example/repo/pull/104"
Y1="$(commit_change "$REPO_B" "Chore cleanup" file.txt "y1")"
set_pr "$Y1" "chore/cleanup" 105 "Chore cleanup" "https://github.com/example/repo/pull/105"
N1="$(commit_change "$REPO_B" "Commit without pull request" file.txt "n1")"
S1="$(commit_change "$REPO_B" "Skip this one

Body mentions [skip release] marker." file.txt "s1")"
S2="$(commit_change "$REPO_B" "[skip release] skip in subject" file.txt "s2")"

PLAN_B="$TMP_DIR/plan-b"
CALLS_B="$TMP_DIR/calls-b.txt"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_CALLS="$CALLS_B" FAKE_GH_DIR="$FAKE_GH_DIR" \
        GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO_B/scripts/plan-release.sh" "$PLAN_B" > "$TMP_DIR/plan-b.out" 2>&1; then
    pass "plan succeeds for several commits with branch variants and skip marker"
else
    fail_test "plan succeeds for several commits with branch variants and skip marker: $(cat "$TMP_DIR/plan-b.out")"
fi

assert_true "multi-commit candidates are ordered oldest to newest" \
    test "$(cut -f1 "$PLAN_B/candidates.tsv" | tr '\n' ' ')" = "$M1 $F1 $X1 $D1 $Y1 $N1 "
assert_true "major branch bumps major to 1.0.0" \
    test "$(cut -f2,3 "$PLAN_B/candidates.tsv" | sed -n '1p')" = "$(printf 'major\t1.0.0')"
assert_true "feature branch bumps minor to 1.1.0" \
    test "$(cut -f2,3 "$PLAN_B/candidates.tsv" | sed -n '2p')" = "$(printf 'minor\t1.1.0')"
assert_true "fix branch bumps patch to 1.1.1" \
    test "$(cut -f2,3 "$PLAN_B/candidates.tsv" | sed -n '3p')" = "$(printf 'patch\t1.1.1')"
assert_true "doc branch bumps patch to 1.1.2" \
    test "$(cut -f2,3 "$PLAN_B/candidates.tsv" | sed -n '4p')" = "$(printf 'patch\t1.1.2')"
assert_true "other branch prefix bumps patch to 1.1.3" \
    test "$(cut -f2,3 "$PLAN_B/candidates.tsv" | sed -n '5p')" = "$(printf 'patch\t1.1.3')"
assert_true "no-PR commit bumps patch to 1.1.4 with placeholder metadata" \
    test "$(cut -f1-7 "$PLAN_B/candidates.tsv" | sed -n '6p')" = \
    "$(printf '%s\tpatch\t1.1.4\t-\t0\t-\t-' "$N1")"
assert_true "skip marker commits are skipped and recorded" \
    test "$(cut -f1,2 "$PLAN_B/skipped.tsv" | tr '\n' ' ')" = \
    "$(printf '%s\tskip-marker %s\tskip-marker ' "$S1" "$S2")"
assert_true "skip marker in commit body skips without changing later versions" \
    test "$(cut -f3 "$PLAN_B/candidates.tsv" | tr '\n' ' ')" = "1.0.0 1.1.0 1.1.1 1.1.2 1.1.3 1.1.4 "
assert_true "matrix.json includes every candidate in order" \
    test "$(cat "$PLAN_B/matrix.json")" = \
    "$(printf '["%s","%s","%s","%s","%s","%s"]' "$M1" "$F1" "$X1" "$D1" "$Y1" "$N1")"
assert_true "skipped commits do not trigger PR lookups" \
    bash -c 'if grep -qE "'"$S1"'|'"$S2"'" "'"$CALLS_B"'"; then exit 1; fi'
assert_true "no-PR commit still triggers a PR lookup" \
    grep -q "api repos/fixture/repo/commits/$N1/pulls" "$CALLS_B"

# --- 4.1: already-tagged commit guard inside the planned range -----------
REPO_C="$(new_repo already-tagged)"
git -C "$REPO_C" tag v0.3.0
BASE_C="$(commit_change "$REPO_C" "Release 1.0.0 base" file.txt "c0")"
git -C "$REPO_C" tag v1.0.0 "$BASE_C"
CAND_C="$(commit_change "$REPO_C" "Feature after base" file.txt "c1")"
set_pr "$CAND_C" "feature/after-base" 201 "Feature after base" "https://github.com/example/repo/pull/201"
TAGGED_C="$(commit_change "$REPO_C" "Already tagged commit" file.txt "c2")"
git -C "$REPO_C" tag v0.3.1 "$TAGGED_C"
# This lower tag is not the latest version; ensure the commit is still
# skipped as already-tagged and is not tagged or versioned again.
PLAN_C="$TMP_DIR/plan-c"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO_C/scripts/plan-release.sh" "$PLAN_C" > "$TMP_DIR/plan-c.out" 2>&1; then
    pass "plan succeeds with an already-tagged commit in the candidate range"
else
    fail_test "plan succeeds with an already-tagged commit in the candidate range: $(cat "$TMP_DIR/plan-c.out")"
fi
assert_true "latest vX.Y.Z tag is the base (v1.0.0)" \
    test "$(cat "$PLAN_C/base.tsv")" = "$(printf 'v1.0.0\t1.0.0')"
assert_true "already-tagged commit is skipped and un-tagged commit is the only candidate" \
    test "$(cut -f1 "$PLAN_C/candidates.tsv")" = "$CAND_C"
assert_true "already-tagged commit records its tag as the skip reason" \
    grep -q "$(printf '%s\talready-tagged:v0.3.1\t' "$TAGGED_C")" "$PLAN_C/skipped.tsv"

# --- 4.1: no-tag repository starts from 0.0.0 ----------------------------
REPO_D="$(new_repo no-tags)"
R0="$(git -C "$REPO_D" rev-parse HEAD)"
DF="$(commit_change "$REPO_D" "Add feature without tag" file.txt "d1")"
set_pr "$DF" "feature/first-feature" 301 "First feature" "https://github.com/example/repo/pull/301"
DX="$(commit_change "$REPO_D" "Fix without tag" file.txt "d2")"
set_pr "$DX" "fix/first-fix" 302 "First fix" "https://github.com/example/repo/pull/302"
PLAN_D="$TMP_DIR/plan-d"
if PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO_D/scripts/plan-release.sh" "$PLAN_D" > "$TMP_DIR/plan-d.out" 2>&1; then
    pass "plan succeeds with no existing tag"
else
    fail_test "plan succeeds with no existing tag: $(cat "$TMP_DIR/plan-d.out")"
fi
assert_true "no-tag base is 0.0.0 with no base tag" \
    test "$(cat "$PLAN_D/base.tsv")" = "$(printf '%s\t0.0.0' '-')"
assert_true "no-tag candidates include all commits oldest to newest with cumulative versions" \
    test "$(cut -f1,2,3 "$PLAN_D/candidates.tsv" | tr '\n' ' ')" = \
    "$(printf '%s\tpatch\t0.0.1 %s\tminor\t0.1.0 %s\tpatch\t0.1.1 ' "$R0" "$DF" "$DX")"

# --- 4.1: PR lookup failure fails planning -------------------------------
assert_failure_contains "planning fails when the PR lookup API call fails" \
    "failed to resolve pull request for commit" \
    env PATH="$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" \
        FAKE_GH_FAIL_SHA="$A_SHA" GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO_A/scripts/plan-release.sh" "$TMP_DIR/plan-fail"

# --- 4.1: git tag enumeration failure fails loudly (no 0.0.0 fallback) ---
REAL_GIT="$(command -v git)"
FAKE_GIT_BIN="$TMP_DIR/fake-git-bin"
mkdir -p "$FAKE_GIT_BIN"
cat > "$FAKE_GIT_BIN/git" <<FAKE_GIT_EOF
#!/bin/bash
for arg in "\$@"; do
    case "\$arg" in
        --merged|--points-at)
            echo "fake git: tag query refused" >&2
            exit 128
            ;;
    esac
done
exec "$REAL_GIT" "\$@"
FAKE_GIT_EOF
chmod +x "$FAKE_GIT_BIN/git"
PLAN_TAG_FAIL="$TMP_DIR/plan-tag-fail"
assert_failure_contains "planning fails loudly when git tag --merged fails" \
    "git tag --merged HEAD failed" \
    env PATH="$FAKE_GIT_BIN:$FAKE_BIN:$PATH" FAKE_GH_DIR="$FAKE_GH_DIR" \
        GITHUB_REPOSITORY="fixture/repo" \
        bash "$REPO_A/scripts/plan-release.sh" "$PLAN_TAG_FAIL"
assert_true "failed tag enumeration does not write a fallback base.tsv" \
    test ! -e "$PLAN_TAG_FAIL/base.tsv"

# --- 4.2: release notes fixtures -----------------------------------------
MAJOR_NOTES="$TMP_DIR/notes-major.md"
if bash "$SCRIPT_DIR/generate-release-notes.sh" 1.0.0 "major/drop-old" 101 \
        "Remove legacy API" "https://github.com/example/repo/pull/101" \
        "Remove legacy API (#101)" > "$MAJOR_NOTES"; then
    pass "generate-release-notes succeeds for a major PR"
else
    fail_test "generate-release-notes succeeds for a major PR"
fi
assert_true "major notes contain PR title, number and link" \
    bash -c 'grep -q "Remove legacy API" "$1" && grep -q "#101" "$1" && grep -q "https://github.com/example/repo/pull/101" "$1"' _ "$MAJOR_NOTES"
assert_true "major notes contain a Breaking changes section naming the PR" \
    awk 'BEGIN { ok = 0 } /^## Breaking changes$/ { section = 1; next } section && /PR #101/ { ok = 1 } END { exit !ok }' "$MAJOR_NOTES"
assert_true "major notes list only the producing PR" \
    bash -c 'test "$(grep -c "PR #" "$1")" -eq 2 && ! grep -qE "#102|#103|Add new feature|Fix bug" "$1"' _ "$MAJOR_NOTES"

for variant in "feature/new-feature|102|Add new feature|https://github.com/example/repo/pull/102" \
               "fix/bug|103|Fix bug|https://github.com/example/repo/pull/103" \
               "doc/update-docs|104|Update docs|https://github.com/example/repo/pull/104" \
               "chore/cleanup|105|Chore cleanup|https://github.com/example/repo/pull/105"; do
    IFS='|' read -r branch number title url <<< "$variant"
    notes="$TMP_DIR/notes-$number.md"
    if bash "$SCRIPT_DIR/generate-release-notes.sh" 0.4.0 "$branch" "$number" \
            "$title" "$url" "Merge $title (#$number)" > "$notes"; then
        pass "generate-release-notes succeeds for $branch"
    else
        fail_test "generate-release-notes succeeds for $branch"
    fi
    assert_true "$branch notes contain PR title, number and link" \
        bash -c 'grep -q "$2" "$1" && grep -q "#$3" "$1" && grep -q "$4" "$1"' _ "$notes" "$title" "$number" "$url"
    assert_true "$branch notes do not contain a Breaking changes section" \
        bash -c '! grep -q "Breaking changes" "$1"' _ "$notes"
    assert_true "$branch notes contain exactly one PR entry" \
        test "$(grep -c 'PR #' "$notes")" -eq 1
done

NOPR_NOTES="$TMP_DIR/notes-nopr.md"
if bash "$SCRIPT_DIR/generate-release-notes.sh" 0.0.1 "-" 0 "-" "-" \
        "Initial commit without PR" > "$NOPR_NOTES"; then
    pass "generate-release-notes succeeds for a commit without a PR"
else
    fail_test "generate-release-notes succeeds for a commit without a PR"
fi
assert_true "no-PR notes contain the commit subject and no Breaking changes section" \
    bash -c 'grep -q "Initial commit without PR" "$1" && ! grep -q "Breaking changes" "$1" && ! grep -q "PR #" "$1"' _ "$NOPR_NOTES"

# --- verification result collection --------------------------------------
COLLECT_CANDIDATES="$TMP_DIR/collect-candidates.tsv"
printf '%s\tminor\t0.4.0\tfeature/x\t10\tTitle\turl\tsubj\n' "shaAAA" > "$COLLECT_CANDIDATES"
printf '%s\tpatch\t0.4.1\tfix/y\t11\tTitle2\turl2\tsubj2\n' "shaBBB" >> "$COLLECT_CANDIDATES"
printf '%s\tpatch\t0.4.2\tfix/z\t12\tTitle3\turl3\tsubj3\n' "shaCCC" >> "$COLLECT_CANDIDATES"
COLLECT_JOBS="$TMP_DIR/collect-jobs.tsv"
cat > "$COLLECT_JOBS" <<'EOF'
plan	success
verify-candidate (shaAAA) / verify-windows	success
verify-candidate (shaAAA) / verify	success
verify-candidate (shaBBB) / verify-windows	failure
verify-candidate (shaBBB) / verify	failure
verify-candidate (shaCCCextra) / verify	success
release	none
EOF
COLLECT_OUT="$TMP_DIR/collect-out.tsv"
if bash "$SCRIPT_DIR/collect-release-verification.sh" "$COLLECT_CANDIDATES" "$COLLECT_JOBS" "$COLLECT_OUT"; then
    pass "collect-release-verification succeeds"
else
    fail_test "collect-release-verification succeeds"
fi
assert_true "verification results map per candidate with missing for absent aggregate job" \
    test "$(cat "$COLLECT_OUT")" = "$(printf 'shaAAA\tsuccess\nshaBBB\tfailure\nshaCCC\tmissing')"
EMPTY_OUT="$TMP_DIR/collect-empty.tsv"
: > "$TMP_DIR/empty-candidates.tsv"
if bash "$SCRIPT_DIR/collect-release-verification.sh" "$TMP_DIR/empty-candidates.tsv" "$COLLECT_JOBS" "$EMPTY_OUT"; then
    pass "collect-release-verification succeeds with no candidates"
else
    fail_test "collect-release-verification succeeds with no candidates"
fi
assert_true "no candidates produces an empty verification file" test ! -s "$EMPTY_OUT"

echo "Release planning/notes self-test: $PASS_COUNT passed, $FAIL_COUNT failed"
if [ "$FAIL_COUNT" -ne 0 ]; then
    exit 1
fi
exit 0
