#!/bin/bash
# Map each release candidate commit to its per-candidate verification result.
#
# Usage:
#   scripts/collect-release-verification.sh <candidates.tsv> <jobs.tsv> <output.tsv>
#
# candidates.tsv is the plan file produced by scripts/plan-release.sh; only its
# first column (commit SHA) is used. jobs.tsv is the current workflow run's job
# list, one `<job-name><TAB><conclusion>` row per line (for example from
# `gh api repos/{owner}/{repo}/actions/runs/{id}/jobs --jq '.jobs[] |
# [.name, (.conclusion // "none")] | @tsv'`). The per-candidate reusable
# workflow runs as matrix job `verify-candidate` and exposes its aggregate job
# named `verify`, so the candidate result is read from the job named exactly
# `verify-candidate (<sha>) / verify`.
#
# output.tsv gets one `<sha><TAB><result>` row per candidate; a candidate with
# no matching aggregate job is reported as `missing`.

set -euo pipefail

usage() {
    echo "Usage: scripts/collect-release-verification.sh <candidates.tsv> <jobs.tsv> <output.tsv>"
}

if [ "$#" -ne 3 ]; then
    usage >&2
    echo "ERROR: collect-release-verification: expected 3 arguments, got $#" >&2
    exit 1
fi

candidates_file="$1"
jobs_file="$2"
output_file="$3"

if [ ! -f "$candidates_file" ]; then
    echo "ERROR: candidates file does not exist: $candidates_file" >&2
    exit 1
fi
if [ ! -f "$jobs_file" ]; then
    echo "ERROR: jobs file does not exist: $jobs_file" >&2
    exit 1
fi

output_dir="$(dirname -- "$output_file")"
if ! mkdir -p -- "$output_dir"; then
    echo "ERROR: cannot create output directory: $output_dir" >&2
    exit 1
fi
: > "$output_file"

while IFS=$'\t' read -r sha _rest; do
    [ -n "$sha" ] || continue
    status="$(awk -F '\t' -v wanted="verify-candidate ($sha) / verify" '
        $1 == wanted { result = $2 }
        END { if (result != "") print result }
    ' "$jobs_file")"
    if [ -z "$status" ]; then
        status="missing"
    fi
    printf '%s\t%s\n' "$sha" "$status" >> "$output_file"
done < "$candidates_file"
