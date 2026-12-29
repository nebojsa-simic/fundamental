#!/bin/bash

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! cd "$SCRIPT_DIR"; then
    echo "Cannot enter the repository root: $SCRIPT_DIR"
    exit 1
fi

SELF="$SCRIPT_DIR/$(basename "${BASH_SOURCE[0]}")"

compile_worker() {
    suite="$1"
    tmp_dir="$2"
    test_dir="tests/$suite"
    label="tests/$suite"
    result_file="$tmp_dir/$suite.result"

    echo "Compiling tests in $label"
    if ( cd "$test_dir" && rm -f ./test && bash ./build-linux-amd64.sh ); then
        if [ -f "${test_dir}/test" ]; then
            printf '%s\t%s\n' "$label" "built" > "$result_file"
        else
            echo "Skipping $label - build produced no test binary"
            printf '%s\t%s\n' "$label" "skipped" > "$result_file"
        fi
    else
        echo "FAILED (build) $label"
        printf '%s\t%s\n' "$label" "build" > "$result_file"
    fi
}

if [ "${1:-}" = "--compile-worker" ]; then
    compile_worker "$2" "$3"
    exit $?
fi

echo "Running test source policy gate..."
if ! bash "$SCRIPT_DIR/check-test-stdlib.sh"; then
    echo "POLICY FAILURE: test source policy check failed; skipping all suites."
    exit 1
fi

tmp_dir="$(mktemp -d)" || {
    echo "Cannot create temporary directory" >&2
    exit 1
}

use_setsid=0
if command -v setsid >/dev/null 2>&1; then
    use_setsid=1
fi

kill_pid_tree() {
    local target="$1"
    local pid ppid
    while read -r pid ppid; do
        if [ "$ppid" = "$target" ]; then
            kill_pid_tree "$pid"
        fi
    done < <(ps -eo pid=,ppid= 2>/dev/null)
    kill -TERM "$target" 2>/dev/null || true
}

cleanup() {
    trap - INT TERM EXIT
    local pids
    pids="$(jobs -p)"
    if [ -n "$pids" ]; then
        local pid
        for pid in $pids; do
            if [ "$use_setsid" -eq 1 ]; then
                kill -TERM -- "-$pid" 2>/dev/null || kill_pid_tree "$pid"
            else
                kill_pid_tree "$pid"
            fi
        done
    fi
    wait 2>/dev/null || true
    if [ -n "${tmp_dir:-}" ] && [ -d "$tmp_dir" ]; then
        rm -rf "$tmp_dir"
    fi
}

trap cleanup EXIT
trap 'cleanup; exit 130' INT
trap 'cleanup; exit 143' TERM

suites=()
while IFS= read -r suite; do
    suites+=("$suite")
done < <(
    for test_dir in tests/*/; do
        [ -d "$test_dir" ] || continue
        suite="${test_dir%/}"
        printf '%s\n' "${suite#tests/}"
    done | LC_ALL=C sort
)

skipped=0
buildable=()
for suite in "${suites[@]}"; do
    if [ ! -f "tests/$suite/build-linux-amd64.sh" ]; then
        echo "Skipping tests/$suite - no build-linux-amd64.sh"
        skipped=$((skipped + 1))
    else
        buildable+=("$suite")
    fi
done

max_jobs="$(nproc 2>/dev/null || echo 1)"
case "$max_jobs" in
    ''|*[!0-9]*|0) max_jobs=1 ;;
esac

launch_worker() {
    local suite="$1"
    if [ "$use_setsid" -eq 1 ]; then
        setsid bash "$SELF" --compile-worker "$suite" "$tmp_dir" &
    else
        bash "$SELF" --compile-worker "$suite" "$tmp_dir" &
    fi
}

supports_wait_n=0
if [ "${BASH_VERSINFO[0]:-0}" -gt 4 ] ||
    { [ "${BASH_VERSINFO[0]:-0}" -eq 4 ] && [ "${BASH_VERSINFO[1]:-0}" -ge 3 ]; }; then
    supports_wait_n=1
fi

if [ "$supports_wait_n" -eq 1 ]; then
    running=0
    for suite in "${buildable[@]}"; do
        launch_worker "$suite"
        running=$((running + 1))
        if [ "$running" -ge "$max_jobs" ]; then
            wait -n 2>/dev/null || true
            running=$((running - 1))
        fi
    done
    wait 2>/dev/null || true
else
    for suite in "${buildable[@]}"; do
        launch_worker "$suite"
        wait 2>/dev/null || true
    done
fi

passed=0
failed_count=0
failed=()

for suite in "${suites[@]}"; do
    test_dir="tests/$suite"
    label="tests/$suite"

    if [ ! -f "${test_dir}/build-linux-amd64.sh" ]; then
        continue
    fi

    result_file="$tmp_dir/$suite.result"
    outcome=""
    if [ -r "$result_file" ]; then
        IFS=$'\t' read -r _recorded_label outcome < "$result_file" || true
    fi

    case "$outcome" in
        built)
            if ( cd "$test_dir" && ./test ); then
                passed=$((passed + 1))
            else
                echo "FAILED (test) $label"
                failed+=("$label[test]")
                failed_count=$((failed_count + 1))
            fi
            ;;
        skipped)
            skipped=$((skipped + 1))
            ;;
        *)
            if [ "$outcome" != "build" ]; then
                echo "FAILED (build) $label"
            fi
            failed+=("$label[build]")
            failed_count=$((failed_count + 1))
            ;;
    esac
done

echo ""
echo "=== Test suite summary ==="
if [ "$failed_count" -ne 0 ]; then
    echo "Failed suites:"
    for entry in "${failed[@]}"; do
        echo "  - $entry"
    done
    echo "passed=$passed failed=$failed_count skipped=$skipped"
    exit 1
fi

if [ "$passed" -eq 0 ]; then
    echo "No test suite was run - check the tests directory"
    exit 1
fi

echo "passed=$passed failed=0 skipped=$skipped"
echo "All tests completed successfully"
exit 0
