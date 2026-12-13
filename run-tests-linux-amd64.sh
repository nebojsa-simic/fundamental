#!/bin/bash

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! cd "$SCRIPT_DIR"; then
    echo "Cannot enter the repository root: $SCRIPT_DIR"
    exit 1
fi

passed=0
skipped=0
failed_count=0
failed=()

for test_dir in tests/*/; do
    [ -d "$test_dir" ] || continue

    suite="${test_dir%/}"
    suite="${suite#tests/}"
    label="tests/$suite"

    if [ ! -f "${test_dir}build-linux-amd64.sh" ]; then
        echo "Skipping $label - no build-linux-amd64.sh"
        skipped=$((skipped + 1))
        continue
    fi

    echo "Compiling tests in $label"
    if ! ( cd "$test_dir" && rm -f ./test && bash ./build-linux-amd64.sh ); then
        echo "FAILED (build) $label"
        failed+=("$label[build]")
        failed_count=$((failed_count + 1))
        continue
    fi

    if [ ! -f "${test_dir}test" ]; then
        echo "Skipping $label - build produced no test binary"
        skipped=$((skipped + 1))
        continue
    fi

    if ! ( cd "$test_dir" && ./test ); then
        echo "FAILED (test) $label"
        failed+=("$label[test]")
        failed_count=$((failed_count + 1))
        continue
    fi

    passed=$((passed + 1))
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
