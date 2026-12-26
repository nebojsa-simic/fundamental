#!/bin/bash

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! cd "$SCRIPT_DIR"; then
    echo "Cannot enter the repository root: $SCRIPT_DIR"
    exit 1
fi

SELF="$SCRIPT_DIR/$(basename "${BASH_SOURCE[0]}")"

# Hard-coded run allowlist: the seven self-contained demos that build AND run
# to exit 0 with no arguments, fixtures, input, network, or model. Binary names
# are ./demo except pem-inspect and bignumber-calc, which produce their own
# named binaries (handled by the generic ./demo -> ./<demo> preference).
is_run_allowlisted() {
    case "$1" in
        console|logging|ini-config|gltf-parser|pem-inspect|trace|bignumber-calc)
            return 0
            ;;
        *)
            return 1
            ;;
    esac
}

# Skip reasons for every demo that is built but NOT run.
run_skip_reason() {
    case "$1" in
        network-server|object-pool) echo "blocking server" ;;
        shutdown) echo "waits for Ctrl+C" ;;
        batch-renamer|log-analyzer|gzip-decompress|untar)
            echo "needs command-line arguments"
            ;;
        github-fetch) echo "needs network" ;;
        gguf-probe|meta-probe|gpt-demo) echo "needs model file" ;;
        *) echo "not in the run allowlist" ;;
    esac
}

compile_worker() {
    demo="$1"
    tmp_dir="$2"
    demo_dir="demos/$demo"
    label="demos/$demo"
    result_file="$tmp_dir/$demo.result"

    echo "Compiling demo $label"
    if ( cd "$demo_dir" && rm -f ./demo "./$demo" && bash ./build-linux-amd64.sh ); then
        printf '%s\t%s\n' "$label" "built" > "$result_file"
    else
        echo "FAILED (build) $label"
        printf '%s\t%s\n' "$label" "build" > "$result_file"
    fi
}

if [ "${1:-}" = "--compile-worker" ]; then
    compile_worker "$2" "$3"
    exit $?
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

demos=()
while IFS= read -r demo; do
    demos+=("$demo")
done < <(
    for demo_dir in demos/*/; do
        [ -d "$demo_dir" ] || continue
        demo="${demo_dir%/}"
        printf '%s\n' "${demo#demos/}"
    done | LC_ALL=C sort
)

skipped=0
buildable=()
for demo in "${demos[@]}"; do
    if [ ! -f "demos/$demo/build-linux-amd64.sh" ]; then
        echo "Skipping demos/$demo - no build-linux-amd64.sh"
        skipped=$((skipped + 1))
    else
        buildable+=("$demo")
    fi
done

max_jobs="$(nproc 2>/dev/null || echo 1)"
case "$max_jobs" in
    ''|*[!0-9]*|0) max_jobs=1 ;;
esac

launch_worker() {
    local demo="$1"
    if [ "$use_setsid" -eq 1 ]; then
        setsid bash "$SELF" --compile-worker "$demo" "$tmp_dir" &
    else
        bash "$SELF" --compile-worker "$demo" "$tmp_dir" &
    fi
}

supports_wait_n=0
if [ "${BASH_VERSINFO[0]:-0}" -gt 4 ] ||
    { [ "${BASH_VERSINFO[0]:-0}" -eq 4 ] && [ "${BASH_VERSINFO[1]:-0}" -ge 3 ]; }; then
    supports_wait_n=1
fi

if [ "$supports_wait_n" -eq 1 ]; then
    running=0
    for demo in "${buildable[@]}"; do
        launch_worker "$demo"
        running=$((running + 1))
        if [ "$running" -ge "$max_jobs" ]; then
            wait -n 2>/dev/null || true
            running=$((running - 1))
        fi
    done
    wait 2>/dev/null || true
else
    for demo in "${buildable[@]}"; do
        launch_worker "$demo"
        wait 2>/dev/null || true
    done
fi

passed=0
failed_count=0
failed=()

for demo in "${demos[@]}"; do
    demo_dir="demos/$demo"
    label="demos/$demo"

    if [ ! -f "${demo_dir}/build-linux-amd64.sh" ]; then
        continue
    fi

    result_file="$tmp_dir/$demo.result"
    outcome=""
    if [ -r "$result_file" ]; then
        IFS=$'\t' read -r _recorded_label outcome < "$result_file" || true
    fi

    case "$outcome" in
        built)
            if ! is_run_allowlisted "$demo"; then
                reason="$(run_skip_reason "$demo")"
                echo "Skipping $label - $reason"
                skipped=$((skipped + 1))
                continue
            fi
            binary=""
            if [ -f "${demo_dir}/demo" ]; then
                binary="./demo"
            elif [ -f "${demo_dir}/${demo}" ]; then
                binary="./${demo}"
            fi
            if [ -z "$binary" ]; then
                echo "FAILED (run) $label"
                failed+=("$label[run]")
                failed_count=$((failed_count + 1))
                continue
            fi
            if ( cd "$demo_dir" && "$binary" ); then
                passed=$((passed + 1))
            else
                echo "FAILED (run) $label"
                failed+=("$label[run]")
                failed_count=$((failed_count + 1))
            fi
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
echo "=== Demo summary ==="
if [ "$failed_count" -ne 0 ]; then
    echo "Failed demos:"
    for entry in "${failed[@]}"; do
        echo "  - $entry"
    done
    echo "passed=$passed failed=$failed_count skipped=$skipped"
    exit 1
fi

if [ "$passed" -eq 0 ]; then
    echo "No demo was run - check the demos directory"
    exit 1
fi

echo "passed=$passed failed=0 skipped=$skipped"
echo "All demos completed successfully"
exit 0
