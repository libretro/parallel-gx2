#!/bin/sh
# The stages the shader decompiler writes for the deko3d renderer
# (test/decompiler, DECOMPILER_DEKO3D_OUT: Direct3D's dialect rewritten by
# Deko3D/dk_glsl.c) compiled by uam, deko3d's GLSL compiler, as the renderer
# compiles them on its compile threads; then each module read as the
# renderer reads it (dksh_check). Every stage must compile. UAM names uam
# (from devkitPro's uam, built as the workflow builds it); without it the
# test fails where DEKO3D_REQUIRE_UAM is set and is skipped otherwise.
# DEKO3D_COUNT sets how many random shaders. Where UAM2_SRC and UAM2RT name
# uam2 and its runtime library, every stage goes the Switch 2's way too
# (dk_uam2_check). DEKO3D_INCLUDE names where deko3d.h is.
set -e
cd "$(dirname "$0")"
# the core's own stages, made ahead for each console (bake.c)
make -s baked_check1${EXE:-} baked_check2${EXE:-}
./baked_check1${EXE:-} ../../src/Cafe/HW/Latte/Renderer/RendererOuputShader.cpp
./baked_check2${EXE:-} ../../src/Cafe/HW/Latte/Renderer/RendererOuputShader.cpp
UAM=${UAM:-uam}
if ! command -v "$UAM" >/dev/null 2>&1; then
	if [ -n "$DEKO3D_REQUIRE_UAM" ]; then
		echo "FAIL: DEKO3D_REQUIRE_UAM is set but uam ($UAM) is not there"
		exit 1
	fi
	echo "skip: no uam"
	exit 0
fi
make -s
make -s -C ../decompiler
OUT=$(pwd)/stages
rm -rf "$OUT" modules
mkdir -p "$OUT" modules
DEC="../decompiler/decompiler_test${EXE:-}"
command -v timeout >/dev/null 2>&1 && DEC="timeout 900 $DEC"
DECOMPILER_DEKO3D_OUT="$OUT" $DEC modules "${DEKO3D_COUNT:-300}" > decompiler.log 2>&1 || { cat decompiler.log; exit 1; }
total=0
failed=0
for f in "$OUT"/*.glsl; do
	[ -f "$f" ] || continue
	base=$(basename "$f" .glsl)
	case "$base" in
		vs*) stage=vert ;;
		gs*) stage=geom ;;
		*) stage=frag ;;
	esac
	total=$((total + 1))
	if ! "$UAM" -s "$stage" -o "$OUT/$base.dksh" "$f" > "$OUT/$base.log" 2>&1; then
		failed=$((failed + 1))
		if [ "$failed" -le 5 ]; then
			echo "FAIL: uam refused $base:"
			grep -v "^warning" "$OUT/$base.log" | head -5
		fi
	fi
done
echo "deko3d shaders: $total stages written, $failed refused by uam"
# too few written means the lane no longer sees what the renderer decompiles
[ "$total" -ge "${DEKO3D_MIN:-100}" ] || { echo "FAIL: only $total stages written"; exit 1; }
[ "$failed" = 0 ]
./dksh_check${EXE:-} "$OUT"/*.dksh
if [ -n "$UAM_SRC" ]; then
	make -s dk_uam_check${EXE:-} UAM_SRC="$UAM_SRC"
	./dk_uam_check${EXE:-} "$OUT"/*.glsl
elif [ -n "$DEKO3D_REQUIRE_UAM" ]; then
	echo "FAIL: DEKO3D_REQUIRE_UAM is set but UAM_SRC is not"
	exit 1
fi
if [ -n "$UAM2RT" ]; then
	make -s dk_uam2_check${EXE:-}
	./dk_uam2_check${EXE:-} "$OUT"/*.vk
fi
rm -rf "$OUT" modules decompiler.log
