#!/bin/bash
# Run all base functionality validation test suites
# Usage: run_all_tests.sh [model|sim]

set -e

MODE=${1:-model}

# Get script directory
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

echo "=== nextp8 Base Functionality Validation Test Runner ==="
echo "Mode: $MODE"
echo ""

cd "$SCRIPT_DIR"

FAILED_TESTS=()
PASSED_TESTS=()

for dir in [0-9][0-9]_*/; do
    if [ -d "$dir" ]; then
        TEST_NAME="${dir%/}"
        echo "=== Running $TEST_NAME ($MODE) ==="
        if (cd "$dir" && make $MODE > build.log 2>&1); then
            echo "✓ $TEST_NAME $MODE successful"
            PASSED_TESTS+=("$TEST_NAME")
        else
            echo "✗ $TEST_NAME $MODE FAILED"
            FAILED_TESTS+=("$TEST_NAME")
        fi
        echo ""
    fi
done

echo "=== Summary ==="
echo "Passed: ${#PASSED_TESTS[@]}"
echo "Failed: ${#FAILED_TESTS[@]}"

if [ ${#FAILED_TESTS[@]} -gt 0 ]; then
    echo ""
    echo "Failed tests:"
    for test in "${FAILED_TESTS[@]}"; do
        echo "  - $test"
    done
    exit 1
fi

echo ""
echo "All tests $MODE complete!"
exit 0
