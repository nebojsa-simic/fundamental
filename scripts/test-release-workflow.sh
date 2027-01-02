#!/bin/bash
# Static self-test for the release workflow configuration.
#
# Checks that .github/workflows/release.yml triggers on pushes to main with
# serialized concurrency and sufficient permissions, plans candidates, calls
# verify.yml via workflow_call with each candidate commit SHA as the ref, and
# runs the release script after collecting per-candidate results; also checks
# that verify.yml checks out inputs.ref and logs/asserts the checked-out SHA.
# No network access is used.
#
# Usage: bash ./scripts/test-release-workflow.sh

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
RELEASE_YML="$REPO_ROOT/.github/workflows/release.yml"
VERIFY_YML="$REPO_ROOT/.github/workflows/verify.yml"
RELEASE_SH="$SCRIPT_DIR/release.sh"
PLAN_SH="$SCRIPT_DIR/plan-release.sh"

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

assert_file_contains() {
    local desc="$1" file="$2" pattern="$3"
    if grep -qF -- "$pattern" "$file"; then
        pass "$desc"
    else
        fail_test "$desc (missing: $pattern)"
    fi
}

assert_file_not_contains() {
    local desc="$1" file="$2" pattern="$3"
    if grep -qF -- "$pattern" "$file"; then
        fail_test "$desc (found forbidden: $pattern)"
    else
        pass "$desc"
    fi
}

for required in "$RELEASE_YML" "$VERIFY_YML" "$RELEASE_SH" "$PLAN_SH"; do
    if [ ! -f "$required" ]; then
        echo "ERROR: required file not found: $required" >&2
        exit 1
    fi
done

tmp_root="${TMPDIR:-/tmp}"
if ! TMP_DIR="$(mktemp -d "$tmp_root/fundamental-release-workflow-test.XXXXXX")"; then
    echo "ERROR: cannot create temporary directory under $tmp_root" >&2
    exit 1
fi
cleanup() {
    rm -rf -- "$TMP_DIR"
}
trap cleanup EXIT

tr -d '\r' < "$RELEASE_YML" > "$TMP_DIR/release.yml"
tr -d '\r' < "$VERIFY_YML" > "$TMP_DIR/verify.yml"
RELEASE_NORM="$TMP_DIR/release.yml"
VERIFY_NORM="$TMP_DIR/verify.yml"

assert_file_contains "release workflow triggers on push to main" "$RELEASE_NORM" "  push:"
if awk '
    /^on:$/ { on = 1; next }
    on && /^  push:$/ { push = 1; next }
    push && /^    branches:$/ { branches = 1; next }
    branches && /^      - main$/ { main = 1 }
    END { exit !(on && push && branches && main) }
' "$RELEASE_NORM"; then
    pass "push trigger is scoped to the main branch"
else
    fail_test "push trigger is scoped to the main branch"
fi
assert_file_not_contains "release workflow is not triggered by pull requests" "$RELEASE_NORM" "pull_request:"
assert_file_contains "release workflow serializes runs in one concurrency group" "$RELEASE_NORM" "  group: release-main"
assert_file_contains "release concurrency does not cancel in-progress runs" "$RELEASE_NORM" "  cancel-in-progress: false"
assert_file_contains "release workflow has contents: write permission" "$RELEASE_NORM" "contents: write"
assert_file_contains "release workflow has actions: read permission for job results" "$RELEASE_NORM" "actions: read"
assert_file_contains "release checkout fetches full history" "$RELEASE_NORM" "fetch-depth: 0"
assert_file_contains "release checkout fetches tags" "$RELEASE_NORM" "fetch-tags: true"
assert_file_contains "plan step runs plan-release.sh" "$RELEASE_NORM" "bash ./scripts/plan-release.sh"
assert_file_contains "plan exposes matrix candidates from matrix.json" "$RELEASE_NORM" "plan_dir/matrix.json"
assert_file_contains "release workflow calls verify.yml via workflow_call" "$RELEASE_NORM" "uses: ./.github/workflows/verify.yml"
assert_file_contains "verify matrix uses candidate commit SHAs from the plan" "$RELEASE_NORM" "candidate: \${{ fromJSON(needs.plan.outputs.candidates) }}"
assert_file_contains "verify call passes each candidate commit SHA as ref" "$RELEASE_NORM" "ref: \${{ matrix.candidate }}"
assert_file_contains "verify matrix does not fail fast so later candidates still verify" "$RELEASE_NORM" "fail-fast: false"
assert_file_contains "release job runs even when candidate verification failed" "$RELEASE_NORM" "if: always() && needs.plan.result == 'success'"
assert_file_contains "release job collects per-candidate verification results" "$RELEASE_NORM" "scripts/collect-release-verification.sh"
assert_file_contains "release job runs the release script" "$RELEASE_NORM" "bash ./scripts/release.sh"
assert_file_not_contains "release workflow never force-pushes" "$RELEASE_NORM" "--force"
assert_file_contains "release script packages/validates before creating tags" "$RELEASE_SH" "prepare_assets \"\$sha\" \"\$next_version\""
if awk '
    /prepare_assets "\$sha" "\$next_version"/ { prep = NR }
    /git -C "\$REPO_ROOT" tag "\$tag" "\$sha"/ { tag = NR }
    END { exit !(prep > 0 && tag > 0 && prep < tag) }
' "$RELEASE_SH"; then
    pass "release packages and validates the archive before creating the tag"
else
    fail_test "release packages and validates the archive before creating the tag"
fi
assert_file_not_contains "release script never force-pushes or moves tags" "$RELEASE_SH" "--force"
assert_file_contains "release script creates a lightweight tag at the verified commit" "$RELEASE_SH" "git -C \"\$REPO_ROOT\" tag \"\$tag\" \"\$sha\""
assert_file_contains "release script pushes the tag without force" "$RELEASE_SH" "git -C \"\$REPO_ROOT\" push origin \"refs/tags/\$tag\""
assert_file_contains "release script verifies the exact asset set before publishing" "$RELEASE_SH" "assets_exact \"\$assets\""
assert_file_contains "release script has descendant/newer-tag ordering guard" "$RELEASE_SH" "find_newer_release_tag \"\$sha\""
assert_file_contains "release script never silently ignores tag enumeration errors" "$RELEASE_SH" "git tag --merged HEAD failed"
assert_file_not_contains "release script does not swallow git tag errors" "$RELEASE_SH" "tag --merged HEAD 2>/dev/null"
assert_file_not_contains "release script does not swallow remote tag errors" "$RELEASE_SH" "ls-remote --tags origin \"refs/tags/\$tag\" 2>/dev/null"
assert_file_contains "release script publishes log without duplicate v" "$RELEASE_SH" "Published release \$tag (\$version) for commit \$sha"

assert_file_contains "verify workflow is callable via workflow_call" "$VERIFY_NORM" "workflow_call:"
assert_file_contains "verify workflow accepts the optional ref input" "$VERIFY_NORM" "ref:"
assert_file_contains "verify workflow checks out the requested ref" "$VERIFY_NORM" "ref: \${{ inputs.ref }}"
assert_file_contains "verify workflow logs the checked-out commit" "$VERIFY_NORM" "Checked-out commit:"
assert_file_contains "verify workflow asserts the checked-out commit matches ref" "$VERIFY_NORM" "does not match ref"
if [ "$(grep -c 'Record checked-out commit' "$VERIFY_NORM")" -ge 3 ] && \
        [ "$(grep -c 'git rev-parse HEAD' "$VERIFY_NORM")" -ge 3 ]; then
    pass "every verify job records and asserts the checked-out candidate commit"
else
    fail_test "every verify job records and asserts the checked-out candidate commit"
fi
if [ "$(grep -c 'ref: \${{ inputs.ref }}' "$VERIFY_NORM")" -ge 3 ]; then
    pass "every verify job checks out inputs.ref"
else
    fail_test "every verify job checks out inputs.ref"
fi

# --- Candidate-tree-safe self-test step (REVIEW-R1-01) --------------------
assert_file_contains "verify self-test step iterates over the new test scripts" "$VERIFY_NORM" "for script in \\"
assert_file_contains "verify self-test step guards each script by file existence" "$VERIFY_NORM" "if [ -f \"\$script\" ]; then"
assert_file_not_contains "verify self-test step does not invoke new tests unconditionally" "$VERIFY_NORM" "bash ./scripts/test-release-plan.sh"
assert_file_not_contains "verify self-test step does not invoke publish tests unconditionally" "$VERIFY_NORM" "bash ./scripts/test-release-publish.sh"
assert_file_not_contains "verify self-test step does not invoke workflow tests unconditionally" "$VERIFY_NORM" "bash ./scripts/test-release-workflow.sh"

ARCHIVE_STEP_SCRIPT="$TMP_DIR/release-selftest-step.sh"
awk '
    /      - name: Test release planning and publishing scripts/ { in_step = 1; next }
    in_step && /        run: \|$/ { in_run = 1; next }
    in_run {
        if ($0 ~ /^          /) {
            sub(/^          /, "")
            print
            next
        }
        if ($0 ~ /^[[:space:]]*$/) {
            print ""
            next
        }
        exit
    }
' "$VERIFY_NORM" > "$ARCHIVE_STEP_SCRIPT"
if [ -s "$ARCHIVE_STEP_SCRIPT" ] && grep -q 'for script in' "$ARCHIVE_STEP_SCRIPT"; then
    pass "archive self-test step body extracted from verify.yml"
else
    fail_test "archive self-test step body extracted from verify.yml"
fi

# Simulated pre-slice candidate tree (like b588c02) has none of the new tests.
OLD_TREE="$TMP_DIR/old-candidate-tree"
mkdir -p "$OLD_TREE/scripts"
printf '#!/bin/bash\nexit 0\n' > "$OLD_TREE/scripts/test-release-archive.sh"
OLD_STEP_OUT="$TMP_DIR/old-tree-step.out"
if (cd "$OLD_TREE" && bash "$ARCHIVE_STEP_SCRIPT") > "$OLD_STEP_OUT" 2>&1; then
    pass "verify self-test step succeeds on an old tree without the new scripts"
else
    fail_test "verify self-test step succeeds on an old tree without the new scripts: $(cat "$OLD_STEP_OUT")"
fi
if grep -q "Skipping ./scripts/test-release-plan.sh" "$OLD_STEP_OUT" && \
        grep -q "Ran 0 release planning/publishing self-test(s)" "$OLD_STEP_OUT" && \
        ! grep -q "Running ./scripts/test-release-plan.sh" "$OLD_STEP_OUT"; then
    pass "old tree step skips all absent new self-tests without running them"
else
    fail_test "old tree step skips all absent new self-tests without running them: $(cat "$OLD_STEP_OUT")"
fi

# A tree containing all three scripts runs every one of them.
NEW_TREE="$TMP_DIR/new-candidate-tree"
mkdir -p "$NEW_TREE/scripts"
for name in test-release-plan test-release-publish test-release-workflow; do
    printf '#!/bin/bash\necho "%s" >> ran.log\n' "$name" > "$NEW_TREE/scripts/$name.sh"
    chmod +x "$NEW_TREE/scripts/$name.sh"
done
NEW_STEP_OUT="$TMP_DIR/new-tree-step.out"
if (cd "$NEW_TREE" && bash "$ARCHIVE_STEP_SCRIPT") > "$NEW_STEP_OUT" 2>&1; then
    pass "verify self-test step runs on a new tree with all three scripts"
else
    fail_test "verify self-test step runs on a new tree with all three scripts: $(cat "$NEW_STEP_OUT")"
fi
if [ "$(sort "$NEW_TREE/ran.log" 2>/dev/null | tr '\n' ' ')" = "test-release-plan test-release-publish test-release-workflow " ] && \
        grep -q "Ran 3 release planning/publishing self-test(s)" "$NEW_STEP_OUT"; then
    pass "new tree step runs all three present self-tests"
else
    fail_test "new tree step runs all three present self-tests (ran: $(cat "$NEW_TREE/ran.log" 2>/dev/null); out: $(cat "$NEW_STEP_OUT"))"
fi

# A failing present self-test still fails the step.
FAIL_TREE="$TMP_DIR/failing-candidate-tree"
mkdir -p "$FAIL_TREE/scripts"
printf '#!/bin/bash\nexit 7\n' > "$FAIL_TREE/scripts/test-release-publish.sh"
if (cd "$FAIL_TREE" && bash "$ARCHIVE_STEP_SCRIPT") > "$TMP_DIR/fail-tree-step.out" 2>&1; then
    fail_test "verify self-test step propagates a failing present self-test"
else
    pass "verify self-test step propagates a failing present self-test"
fi

echo "Release workflow self-test: $PASS_COUNT passed, $FAIL_COUNT failed"
if [ "$FAIL_COUNT" -ne 0 ]; then
    exit 1
fi
exit 0
