#!/bin/sh
# The Direct3D 11 renderer's device layer on a runtime (d3d11_device_test.c):
# WARP on Windows. RUNNER prefixes the program (wine elsewhere, with DXVK
# beside it and D3D11_TEST_HARDWARE=1, as wine has no WARP).
set -e
cd "$(dirname "$0")"
make -s
RUN="${RUNNER:-}"
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./d3d11_device_test.exe
