#!/bin/sh
# A Wii U program run in the core by a frontend of the test's (frontend.c)
# and its frame checked, through each graphics API given in APIS: on Linux
# Vulkan (lavapipe will do), on Windows Direct3D 11 and 12 on WARP. CORE
# is the core built (../../parallel_gx2_libretro.so or .dll). RUNNER
# prefixes the program (wine elsewhere, with DXVK and vkd3d-proton beside it
# and TITLE_FRAMES_HARDWARE=1). Without a Vulkan device the Vulkan run is
# skipped, said so - a failure with VN_REQUIRE_DEVICE set, as the CIs set it.
set -e
cd "$(dirname "$0")"
make -s
EXE=${EXE:-}
case "${CC:-}" in *mingw*) EXE=.exe ;; esac
[ "${OS:-}" = Windows_NT ] && EXE=.exe
if [ -z "${CORE:-}" ]; then
	if [ "$EXE" = .exe ]; then CORE=../../parallel_gx2_libretro.dll; else CORE=../../parallel_gx2_libretro.so; fi
fi
if [ -z "${APIS:-}" ]; then
	if [ "$EXE" = .exe ]; then APIS="d3d11 d3d12"; else APIS=vulkan; fi
fi
FRAMES=${FRAMES:-60}
DIR=$(pwd)/dirs
RUN="${RUNNER:-}"
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
status=0
for api in $APIS; do
	rm -rf "$DIR"
	mkdir -p "$DIR"
	TF_DIR=$DIR
	case "${RUNNER:-}" in
		*wine*) TF_DIR="Z:$(printf '%s' "$DIR" | tr '/' '\\')" ;;
	esac
	if [ "$api" = vulkan ] && [ -z "${VN_REQUIRE_DEVICE:-}" ] && ! command -v vulkaninfo >/dev/null 2>&1 \
			&& ! ls /usr/share/vulkan/icd.d/*.json >/dev/null 2>&1; then
		echo "title_frames: no Vulkan device, the Vulkan run skipped"
		continue
	fi
	echo "title_frames: $api"
	if ! TITLE_FRAMES_DIR="$TF_DIR" $RUN ./title_frames$EXE "$CORE" title/title_frames.rpx "$api" "$FRAMES" "$api.ppm"; then
		status=1
		[ -f "$DIR/Cemu/log.txt" ] && tail -40 "$DIR/Cemu/log.txt"
	fi
done
rm -rf "$DIR"
[ $status = 0 ] && echo "title_frames: all passed"
exit $status
