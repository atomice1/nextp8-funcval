#!/bin/bash
# Run all functional validation test suites
# Usage: run_all_tests.sh [model|sim|build]

set -e

MODE=${1:-build}

# Get script directory
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

echo "=== nextp8 Functional Validation Test Runner ==="
echo "Mode: $MODE"
echo ""

# Set SDCARD_IMAGE for 06_sdspi test if not already set
if [ -z "$SDCARD_IMAGE" ] && [ -f "$SCRIPT_DIR/06_sdspi/sdcard.img" ]; then
    export SDCARD_IMAGE="$(cd "$SCRIPT_DIR/06_sdspi" && pwd)/sdcard.img"
    echo "Using sdcard image: $SDCARD_IMAGE"
    echo ""
fi

FAILED_TESTS=()
PASSED_TESTS=()

cd "$SCRIPT_DIR"

for dir in [0-9][0-9]_*/; do
    if [ -d "$dir" ]; then
        TEST_NAME="${dir%/}"
        # Skip 00_menu - it's built separately and includes all other tests
        if [ "$TEST_NAME" == "00_menu" ]; then
            continue
        fi
        echo "=== Building $TEST_NAME ==="
        if (cd "$dir" && make clean > /dev/null && make); then
            echo "✓ $TEST_NAME build successful"
            PASSED_TESTS+=("$TEST_NAME")
        else
            echo "✗ $TEST_NAME build FAILED"
            FAILED_TESTS+=("$TEST_NAME")
        fi

        if [ "$MODE" != "build" ]; then
            echo "=== Running $TEST_NAME ($MODE) ==="
            if (cd "$dir" && make $MODE > /dev/null 2>&1); then
                echo "✓ $TEST_NAME $MODE successful"
            else
                echo "✗ $TEST_NAME $MODE FAILED"
                FAILED_TESTS+=("$TEST_NAME")
            fi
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
if [ "$MODE" == "build" ]; then
    echo "All tests built successfully!"
else
    echo "All tests $MODE complete!"
fi
exit 0
