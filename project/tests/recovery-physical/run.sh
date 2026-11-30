#!/bin/bash
# Build and run the recovery physical-core host suites. Offline only: no
# hardware, no cross toolchain, no make of the firmware tree.
# CC selects the compiler, CFLAGS adds flags (e.g. sanitizers).
set -euo pipefail
DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$DIR/../../.." && pwd)
INT="$ROOT/project/recovery/integration"
CC=${CC:-cc}
CFLAGS=${CFLAGS:-}
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

# shellcheck disable=SC2086
"$CC" $CFLAGS -O2 -Wall -Wextra -DXR_HOST_TEST -I"$DIR" -I"$INT" \
    "$DIR/test_pw_core.c" "$INT/physical_window.c" "$DIR/mock_uboot.c" \
    -o "$OUT/pw_core"
# shellcheck disable=SC2086
"$CC" $CFLAGS -O2 -Wall -Wextra -DXR_HOST_TEST -I"$DIR" -I"$INT" \
    "$DIR/test_adapter.c" "$INT/physical_window.c" \
    "$INT/xr_restore_adapter.c" "$DIR/mock_uboot.c" -o "$OUT/adapter"

"$OUT/pw_core"
"$OUT/adapter"
echo 'ALL PASS recovery-physical host suites'
