#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$SCRIPT_DIR/../.."

CC=gcc
CFLAGS="-I$PROJECT_ROOT/include -Wall -Wextra -g -O0"

SOURCES=(
    "$SCRIPT_DIR/test_json.c"
    "$PROJECT_ROOT/src/json/tokenizer.c"
    "$PROJECT_ROOT/src/string/stringOperations.c"
    "$PROJECT_ROOT/src/string/stringConversion.c"
    "$PROJECT_ROOT/src/string/stringTemplate.c"
    "$PROJECT_ROOT/src/console/console.c"
    "$PROJECT_ROOT/arch/console/linux-amd64/console.c"
    "$PROJECT_ROOT/arch/memory/linux-amd64/memory.c"
    "$PROJECT_ROOT/arch/timing/linux-amd64/timing.c"
)

echo "Building json tests..."
$CC -ffreestanding -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c $CFLAGS "${SOURCES[@]}" -o "$SCRIPT_DIR/test"

echo "Build successful!"
