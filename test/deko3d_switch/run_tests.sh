#!/bin/sh
# The deko3d renderer for the Switch, with devkitPro's devkitA64 and libnx
# (DEVKITPRO, as the devkitpro/devkita64 image sets it): its C89 layers
# compiled as the C89 lane compiles them, warnings as errors; its C++ units
# and the frontend's (CemuLibretro.cpp) compiled with ENABLE_DEKO3D; uam
# built as the library the renderer links (tools/build_uam.sh, from
# UAM_SRC) and its bridge against it; then all of the layers, the bridge,
# uam, deko3d and libnx linked into a Switch program (switch_probe.c, made
# into an NRO): nothing the Switch lacks called. Nothing is run: there is
# no Switch here. The core itself is platform=libnx's (Makefile).
set -e
cd "$(dirname "$0")/../.."
: "${DEVKITPRO:?DEVKITPRO names devkitPro}"
: "${UAM_SRC:?UAM_SRC names a checkout of devkitPro/uam}"
export DEVKITPRO
A=$DEVKITPRO/devkitA64/bin/aarch64-none-elf
ARCH="-march=armv8-a+crc+crypto -mtp=soft -fPIE -D__SWITCH__"
OUT=test/deko3d_switch/build
rm -rf "$OUT"
mkdir -p "$OUT"
DK=src/Cafe/HW/Latte/Renderer/Deko3D
C89="-std=c89 -ansi -pedantic -Werror=pedantic -Werror=declaration-after-statement -Wno-long-long -Wno-variadic-macros -Wall -Wextra -Werror"
INC="-Idependencies/libretro-common/include -isystem dependencies/Vulkan-Headers/include -isystem $DEVKITPRO/libnx/include"
# (the Switch 2's dk_uam2.c and spv_drako3d.c, DEKO3D_SWITCH2=1, want uam2's
# runtime library, which is not here)
LAYERS=$(ls $DK/*.c | grep -v '/dk_uam2\.c$\|/spv_drako3d\.c$')
for f in $LAYERS src/Cafe/HW/Latte/Renderer/granule_heap.c src/Cafe/HW/Latte/Renderer/latte_format.c \
	src/Cafe/HW/Latte/Renderer/d3d_uniforms.c dependencies/libretro-common/encodings/encoding_xxh64.c; do
	$A-gcc $C89 $ARCH -O2 $INC -c "$f" -o "$OUT/$(basename "$f" .c).o"
done
echo "deko3d: $(echo "$LAYERS" | wc -l) C89 layers compiled for the Switch"
CORE="-std=gnu++20 $ARCH -fsyntax-only -DENABLE_LIBRETRO -DRETRO_CORE -DVK_NO_PROTOTYPES -DENABLE_VULKAN -DENABLE_DEKO3D \
	-DEMULATOR_VERSION_MAJOR=0 -DEMULATOR_VERSION_MINOR=0 -DEMULATOR_VERSION_PATCH=0 -DEMULATOR_HASH=0 \
	-Isrc -Isrc/Cafe -Isrc/Common -Isrc/util -Isrc/Cemu -Isrc/input -Isrc/config -Isrc/audio -Isrc/gui -Isrc/gui/interface \
	-Isrc/libretro -Isrc/resource -Idependencies/Vulkan-Headers/include -Idependencies/fmt/include \
	-Idependencies/boost-compat -Idependencies/libusb-config -Idependencies/libretro-common/include \
	-isystem $DEVKITPRO/libnx/include -include src/Common/precompiled.h \
	-Wno-multichar -Wno-invalid-offsetof -Wno-switch -Wno-ignored-attributes -Wno-deprecated-enum-enum-conversion"
for f in $DK/*Deko3D*.cpp src/libretro/CemuLibretro.cpp; do
	$A-g++ $CORE "$f"
done
echo "deko3d: the renderer's and the frontend's C++ compiled for the Switch"
CC=$A-gcc CXX=$A-g++ AR=$A-ar TARGET_FLAGS="$ARCH" tools/build_uam.sh "$UAM_SRC" "$OUT/libuam.a"
$A-g++ -std=gnu++17 $ARCH -O2 -Isrc -I"$UAM_SRC/source" -I"$UAM_SRC/mesa-imported" -I"$UAM_SRC/build/mesa-imported" \
	-I"$UAM_SRC/build/mesa-imported/glsl" -DDESKTOP -D_USE_MATH_DEFINES -w -c $DK/dk_uam.cpp -o "$OUT/dk_uam.o"
$A-gcc $C89 $ARCH -O2 -Isrc/Cafe/HW/Latte/Renderer $INC -c test/deko3d_switch/switch_probe.c -o "$OUT/switch_probe.o"
$A-g++ -specs="$DEVKITPRO/libnx/switch.specs" $ARCH -o "$OUT/switch_probe.elf" "$OUT"/*.o "$OUT/libuam.a" \
	-L"$DEVKITPRO/libnx/lib" -ldeko3d -lnx -lm
"$DEVKITPRO/tools/bin/elf2nro" "$OUT/switch_probe.elf" "$OUT/switch_probe.nro" >/dev/null
echo "deko3d: the layers, uam, deko3d and libnx linked into a Switch program ($(wc -c < "$OUT/switch_probe.nro") octets)"
rm -rf "$OUT"
