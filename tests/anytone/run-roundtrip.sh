#!/bin/sh

set -eu
umask 077

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"

WORK=$(mktemp -d)
trap 'rm -rf -- "$WORK"' EXIT
trap 'exit 1' HUP INT TERM

printf '\n=== Build CodeplugStudio ===\n'

make -j2

printf '\n=== Generate synthetic ATCP fixture ===\n'

perl tests/anytone/generate-fixture.pl \
    "$WORK/synthetic.atcp"

chmod 400 "$WORK/synthetic.atcp"

printf '\n=== Compile regression harness ===\n'

${CC:-cc} \
    -O2 -g -Wall -Wextra -Wpedantic -std=c11 \
    -Icommon/include \
    -Ithird_party \
    -Ibackends/anytone/include \
    -Ibackends/anytone \
    tests/anytone/roundtrip.c \
    common/src/*.o \
    backends/anytone/*.o \
    backends/nicfw/*.o \
    backends/tyt/*.o \
    third_party/cJSON.o \
    -lm -pthread \
    $(pkg-config --libs libusb-1.0) \
    -o "$WORK/roundtrip"

printf '\n=== Execute offline regression ===\n'

"$WORK/roundtrip" \
    "$WORK/synthetic.atcp" \
    "$WORK/binary.atcp" \
    "$WORK/direct.atcp" \
    "$WORK/json.atcp"

printf '\n=== Verify byte-identical round trips ===\n'

FAILED=0

for MODE in binary direct json; do
    if cmp -s "$WORK/synthetic.atcp" "$WORK/$MODE.atcp"; then
        printf '%s: PASS\n' "$MODE"
    else
        printf '%s: FAIL\n' "$MODE"
        FAILED=1
    fi
done

if [ "$FAILED" -ne 0 ]; then
    printf '\nAnyTone round-trip regression: FAIL\n'
    exit 1
fi

printf '\nAnyTone round-trip regression: PASS\n'
