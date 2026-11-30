#!/bin/bash
# Build and run the recovery HTTP application-layer host suite.
# REAL-C extraction of httpd.c driven through its lwIP-facing entry points
# with a host mock; this is NOT a full lwIP/TCP integration test.
# Offline only: no hardware, no cross toolchain, no firmware make.
set -euo pipefail
DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$DIR/../../.." && pwd)
CORE="$ROOT/project/tests/recovery-physical"
INT="$ROOT/project/recovery/integration"
REFINC="${UBOOT_REF_INC:-$ROOT/../uboot-an758x-pbs05/include}"
CC=${CC:-cc}
CFLAGS=${CFLAGS:-}
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

COMMON="-O2 -Wall -Wextra -DXR_HOST_TEST -DCONFIG_XG2010G_RECOVERY \
 -DCONFIG_SYS_LOAD_ADDR=0x90000000 \
 -DCONFIG_HTTPD_SERVER_IP=\"192.168.0.1\" \
 -DCONFIG_HTTPD_SERVER_NETMASK=\"255.255.255.0\" \
 -I$DIR/mockinc -I$CORE -I$INT"

# The committed forwarders default to a reference tree next to the checkout;
# when the configured one resolves, point the compiler at it instead.
REFFLAGS=()
if [ -f "$REFINC/net/httpd-json.h" ]; then
    REFFLAGS=(-DUBOOT_REF_HTTPD_JSON="\"$REFINC/net/httpd-json.h\""
        -DUBOOT_REF_HTTPD_JSMN="\"$REFINC/net/httpd-jsmn.h\"")
fi

# shellcheck disable=SC2086
"$CC" $CFLAGS $COMMON "${REFFLAGS[@]}" "$DIR/test_httpd.c" "$INT/httpd.c" \
    "$INT/physical_window.c" "$INT/xr_restore_adapter.c" \
    "$CORE/mock_uboot.c" "$DIR/mock_httpd.c" -o "$OUT/httpd_suite"

"$OUT/httpd_suite"
echo 'ALL PASS recovery-httpd host suite (application layer; not full lwIP)'
