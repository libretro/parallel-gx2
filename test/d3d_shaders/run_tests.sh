#!/bin/sh
# The stages the shader decompiler writes, compiled by rslc for Direct3D
# (test/decompiler, DECOMPILER_D3D_OUT) and made by Direct3D 11 and 12
# (d3d_probe.c, a Windows program). RUNNER prefixes it (wine elsewhere, with
# DXVK and vkd3d-proton beside it and D3D_PROBE_HARDWARE=1, as wine has no
# WARP). D3D_COUNT sets how many random shaders.
set -e
cd "$(dirname "$0")"
make -s
make -s -C ../decompiler
OUT=$(pwd)/stages
rm -rf "$OUT" modules
mkdir -p "$OUT" modules
DEC="../decompiler/decompiler_test${EXE:-}"
command -v timeout >/dev/null 2>&1 && DEC="timeout 900 $DEC"
DECOMPILER_D3D_OUT="$OUT" $DEC modules "${D3D_COUNT:-300}" > decompiler.log 2>&1 || { cat decompiler.log; exit 1; }
grep "Direct3D" decompiler.log
DIR=$OUT
case "${RUNNER:-}" in
	*wine*) DIR="Z:$(printf '%s' "$OUT" | tr '/' '\\')" ;;
esac
PROBE="${RUNNER:-} ./d3d_probe.exe"
command -v timeout >/dev/null 2>&1 && PROBE="timeout 900 $PROBE"
$PROBE "$DIR"
rm -rf "$OUT" modules decompiler.log
