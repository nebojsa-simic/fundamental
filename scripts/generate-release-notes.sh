#!/bin/bash
# Generate release notes for a single released commit.
#
# Usage:
#   scripts/generate-release-notes.sh <version> <branch> <number> <title> <url> <subject>
#
# Arguments:
#   version  Release version X.Y.Z (used in the heading).
#   branch   Head branch of the pull request that produced the commit, or "-"
#            when the commit has no associated pull request.
#   number   Pull request number, or 0 when there is no pull request.
#   title    Pull request title ("-" when there is no pull request).
#   url      Pull request HTML URL ("-" when there is no pull request).
#   subject  Commit subject used as the fallback when there is no pull request.
#
# The notes describe only the pull request that produced the released commit
# (title, number, and link) so unrelated commits are never listed. A
# `Breaking changes` section naming that pull request is emitted only when the
# head branch starts with `major/`. The output is written to standard output.

set -euo pipefail

usage() {
    echo "Usage: scripts/generate-release-notes.sh <version> <branch> <number> <title> <url> <subject>"
}

fail() {
    echo "ERROR: release notes generation failed: $*" >&2
    exit 1
}

if [ "$#" -ne 6 ]; then
    usage >&2
    fail "expected 6 arguments, got $#"
fi

version="$1"
branch="$2"
number="$3"
title="$4"
url="$5"
subject="$6"

if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    fail "invalid version '$version': expected X.Y.Z with numeric components"
fi
if [[ ! "$number" =~ ^[0-9]+$ ]]; then
    fail "invalid pull request number '$number': expected a non-negative integer"
fi
if [ -z "$branch" ]; then
    branch="-"
fi
if [ -z "$title" ]; then
    title="-"
fi
if [ -z "$url" ]; then
    url="-"
fi
if [ -z "$subject" ]; then
    subject="-"
fi

echo "## fundamental v${version}"
echo

if [ "$number" != "0" ] && [ "$branch" != "-" ]; then
    echo "- PR #${number}: ${title}"
    echo "  ${url}"
    if [[ "$branch" == major/* ]]; then
        echo
        echo "## Breaking changes"
        echo
        echo "- PR #${number}: ${title}"
        echo "  ${url}"
    fi
else
    echo "- Commit: ${subject}"
fi
