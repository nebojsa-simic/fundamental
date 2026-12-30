#!/bin/bash

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! cd "$SCRIPT_DIR"; then
    echo "Cannot enter the repository root: $SCRIPT_DIR"
    exit 1
fi

SELF="$SCRIPT_DIR/$(basename "${BASH_SOURCE[0]}")"

is_elf_executable() {
    local file="$1" header
    [ -f "$file" ] || return 1
    header="$(od -An -v -tx1 -w18 -N 18 -- "$file" 2>/dev/null)" || return 1
    local -a bytes
    read -r -a bytes <<< "$header"
    [ "${#bytes[@]}" -ge 18 ] || return 1
    [ "${bytes[0]}" = "7f" ] && [ "${bytes[1]}" = "45" ] || return 1
    [ "${bytes[2]}" = "4c" ] && [ "${bytes[3]}" = "46" ] || return 1
    [ "${bytes[17]}" = "00" ] || return 1
    [ "${bytes[16]}" = "02" ] || [ "${bytes[16]}" = "03" ]
}

cleanup_before_build() {
    local dir="$1" file
    for file in "$dir"/*; do
        [ -f "$file" ] || continue
        if is_elf_executable "$file"; then
            rm -f -- "$file"
        fi
    done
    rm -f -- "$dir/test"
}

compile_worker() {
    suite="$1"
    tmp_dir="$2"
    test_dir="tests/$suite"
    label="tests/$suite"
    result_file="$tmp_dir/$suite.result"

    echo "Compiling tests in $label"
    if ( cd "$test_dir" && cleanup_before_build "." && bash ./build-linux-amd64.sh ); then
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

audit_binaries() {
    local have_readelf=0 have_nm=0
    if command -v readelf >/dev/null 2>&1; then
        have_readelf=1
    else
        echo "Binary audit skipped: readelf not available (linkage check)"
    fi
    if command -v nm >/dev/null 2>&1; then
        have_nm=1
    else
        echo "Binary audit skipped: nm not available (symbol check)"
    fi
    local -a violations=()
    local suite dir file rel
    for suite in "${buildable[@]}"; do
        dir="tests/$suite"
        for file in "$dir"/*; do
            [ -f "$file" ] || continue
            is_elf_executable "$file" || continue
            rel="$file"
            if [ "$have_readelf" -eq 1 ]; then
                local program_headers dynamic_headers
                program_headers="$(LC_ALL=C readelf -lW "$file" 2>/dev/null || true)"
                case "$program_headers" in
                    *INTERP*) violations+=("$rel: PT_INTERP") ;;
                esac
                dynamic_headers="$(LC_ALL=C readelf -dW "$file" 2>/dev/null || true)"
                case "$dynamic_headers" in
                    *"(NEEDED)"*) violations+=("$rel: DT_NEEDED") ;;
                esac
            fi
            if [ "$have_nm" -eq 1 ]; then
                local nm_output line type sym
                local has_code=0 has_cli=0 has_start=0
                local -a bad=()
                nm_output="$(LC_ALL=C nm "$file" 2>/dev/null || true)"
                if [ -n "$nm_output" ]; then
                    while IFS= read -r line; do
                        [ -n "$line" ] || continue
                        local -a parts
                        read -r -a parts <<< "$line"
                        if [ "${#parts[@]}" -ge 3 ]; then
                            type="${parts[1]}"
                            sym="${parts[2]}"
                            case "$type" in
                                T|t|W|w)
                                    has_code=1
                                    case "$sym" in
                                        cli_main) has_cli=1 ;;
                                        _start|_start_c) has_start=1 ;;
                                        main|__libc_start_main|__mingw_*) bad+=("$sym") ;;
                                    esac
                                    ;;
                            esac
                        fi
                    done <<< "$nm_output"
                fi
                if [ "$has_code" -eq 1 ]; then
                    if [ "$has_cli" -eq 0 ]; then
                        violations+=("$rel: missing defined cli_main")
                    fi
                    if [ "$has_start" -eq 0 ]; then
                        violations+=("$rel: missing defined _start/_start_c")
                    fi
                    local badsym
                    for badsym in "${bad[@]}"; do
                        violations+=("$rel: forbidden symbol $badsym")
                    done
                fi
            fi
        done
    done
    if [ "${#violations[@]}" -gt 0 ]; then
        local violation
        for violation in "${violations[@]}"; do
            echo "Binary policy violation: $violation"
        done
        echo "POLICY FAILURE: test binary audit failed; skipping all suites."
        exit 1
    fi
}

audit_binaries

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
