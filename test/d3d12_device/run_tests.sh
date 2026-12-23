#!/bin/sh
# The Direct3D 12 renderer's device layer on a runtime (d3d12_device_test.c):
# WARP on Windows. RUNNER prefixes the program (wine elsewhere, with
# vkd3d-proton and DXVK's dxgi beside it and D3D12_TEST_HARDWARE=1, as wine
# has no WARP).
set -e
cd "$(dirname "$0")"
make -s
RUN="${RUNNER:-}"
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
# (vkd3d-proton keeps a pipeline cache beside the program: not left behind)
trap 'rm -f vkd3d-proton.cache vkd3d-proton.cache.write' EXIT
$RUN ./d3d12_device_test.exe
