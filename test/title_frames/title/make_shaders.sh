#!/bin/sh
# The title's shaders (shaders.h): each pair compiled together by CafeGLSL's
# glslcompiler (GLSLCOMPILER, built from github.com/Exzap/CafeGLSL) into a
# GFD file, written out as a C array. Run after changing a shader; the
# header is committed, so building the title needs no CafeGLSL.
set -e
cd "$(dirname "$0")"
G=${GLSLCOMPILER:-glslcompiler}
out=shaders.h
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
printf '/* Made by make_shaders.sh from the .vert and .frag files: do not edit. */\n#include <stdint.h>\n' > "$out"
for pair in colour:colour texture:texture instanced:colour; do
	vs=${pair%%:*}
	ps=${pair##*:}
	"$G" -vs "$vs.vert" -ps "$ps.frag" -o "$tmp/$vs.gsh" > /dev/null
	printf '__attribute__((aligned(256))) static const uint8_t s_%s_gsh[] = {\n' "$vs" >> "$out"
	od -An -v -tx1 "$tmp/$vs.gsh" | sed 's/^ *//;s/ *$//;s/\([0-9a-f][0-9a-f]\)/0x\1,/g;s/^/   /' >> "$out"
	printf '};\n' >> "$out"
done
