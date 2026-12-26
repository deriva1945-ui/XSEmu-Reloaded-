#!/usr/bin/env bash
# Runs a build or test command for GitHub Actions and, when it fails, repeats its errors as annotations:
# a run's log needs a GitHub session, its annotations do not.
#
#   scripts/build_report.sh cmake --build build -- -k 0
#   scripts/build_report.sh ctest --test-dir build --output-on-failure
set -uo pipefail

log=$(mktemp)
trap 'rm -f "$log"' EXIT
"$@" 2>&1 | tee "$log"
code=${PIPESTATUS[0]}
[ "$code" -eq 0 ] && exit 0

# GCC, the linker, CMake, ctest and Qt Test, each error once. GitHub keeps ten annotations a step.
grep -E '(error|Error|ERROR)[: ]|undefined reference|^FAIL!|\*\*\*(Failed|Timeout|Exception|Not Run)|^ +(Actual|Expected|Loc:)|terminate called|what\(\):' "$log" \
    | grep -vE '^ninja: |^/[^ ]+/(c\+\+|cc|cmake) |^\[[0-9]+/[0-9]+\]' | awk '!seen[$0]++' | cut -c1-400 | head -c 30000 \
    | awk '
        function flush() { if (part != "") print "::error title=Build report " ++n "::" part; part = "" }
        { gsub(/%/, "%25"); gsub(/\r/, ""); if (length(part) + length($0) > 3200) flush(); part = part $0 "%0A" }
        END { flush() }'
exit "$code"
