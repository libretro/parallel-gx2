#!/bin/sh
# uam (devkitPro's deko3d GLSL compiler, github.com/devkitPro/uam) as the
# static library the deko3d renderer links (HAVE_DEKO3D=1 UAM_DIR=<uam>
# UAM_LIB=<this library>): uam's meson build is run for the build machine
# first - it generates the parsers and tables (bison, flex, Python's mako)
# and makes the uam program the shader tests use - then every source of it
# but its main is compiled again with the target's compiler, with the
# includes and defines meson gave it, into one library.
#
#   tools/build_uam.sh <uam checkout> <library to write>
#
# CC, CXX and AR name the target's compiler and archiver (devkitA64's
# aarch64-none-elf-gcc for the Switch), TARGET_FLAGS its flags
# (-march=armv8-a+crc+crypto -mtp=soft -fPIE for libnx).
set -e
[ $# -eq 2 ] || { echo "usage: $0 <uam checkout> <library to write>"; exit 2; }
UAM=$(cd "$1" && pwd)
LIB=$2
CC=${CC:-cc}
CXX=${CXX:-c++}
AR=${AR:-ar}
command -v meson >/dev/null 2>&1 || { echo "meson is needed"; exit 1; }
command -v ninja >/dev/null 2>&1 || { echo "ninja is needed"; exit 1; }
if [ ! -f "$UAM/build/build.ninja" ]; then
	# (for this machine: CC and CXX are the target's)
	env -u CC -u CXX -u AR meson setup "$UAM/build" "$UAM" >/dev/null
fi
ninja -C "$UAM/build" >/dev/null
OBJ=$UAM/build/target-objects
rm -rf "$OBJ"
mkdir -p "$OBJ"
# the compile commands, as meson wrote them, for the target's compiler:
# each source's includes, defines and language standard, run from meson's
# build directory where its relative includes point
python3 -I - "$UAM/build/compile_commands.json" "$OBJ" > "$OBJ/compile.sh" <<'PY'
import json, shlex, sys, os
entries = json.load(open(sys.argv[1]))
out = sys.argv[2]
print('set -e')
for n, e in enumerate(entries):
    src = e['file']
    if src.endswith('main.cpp') and '/source/' in src.replace('\\', '/'):
        continue
    args = shlex.split(e['command'])
    keep = [a for a in args if a.startswith(('-I', '-D', '-std='))]
    cxx = src.endswith(('.cpp', '.cc'))
    tool = '"$CXX"' if cxx else '"$CC"'
    obj = os.path.join(out, '%04d.o' % n)
    print('(cd %s && %s $TARGET_FLAGS -O2 -ffunction-sections -fdata-sections -w %s -c %s -o %s)' % (
        shlex.quote(e['directory']), tool, ' '.join(shlex.quote(a) for a in keep), shlex.quote(src), shlex.quote(obj)))
PY
CC="$CC" CXX="$CXX" TARGET_FLAGS="${TARGET_FLAGS:-}" sh "$OBJ/compile.sh"
rm -f "$LIB"
"$AR" rcs "$LIB" "$OBJ"/*.o
echo "uam: $(ls "$OBJ"/*.o | wc -l) objects in $LIB"
