#!/usr/bin/env bash
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
git archive 9952620e8c80caaef0bed19bbc8f275b02db338b src/client/game/driving src/common src/client/loader | tar -x -C "$tmp"
game="$tmp/src/client/game"
for test in wheel_dynamics drift_transitions; do
    extra=()
    if [[ $test == drift_transitions ]]; then extra+=("$game/driving/pc_common_control.cpp" "$game/driving/pc_matrix_stack.cpp" "$tmp/src/common/system/exe_image.cpp"); fi
    g++ -std=c++20 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
        -I"$game" -I"$tmp/src/common" -I"$tmp/src/client/loader" -I"$tmp/src" \
        "tools/tests/test_$test.cpp" "$game"/driving/{pc_driving,pc_wheel_dynamics,pc_x87,pc_x87_golden}.cpp \
        "${extra[@]}" -o "$tmp/$test"
    "$tmp/$test"
done
