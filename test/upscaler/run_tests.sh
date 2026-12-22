#!/bin/sh
# The temporal upscaler (upscaler_test.c): its rules, a vertex shader's
# motion variant (through spirv-val where that is installed), and the motion
# vector pass on a Vulkan device. RUNNER prefixes the test (wine for a MinGW
# build); VN_REQUIRE_DEVICE fails it where there is no device. VN_VALIDATE
# runs it under the Khronos validation layer, where any error fails.
set -e
cd "$(dirname "$0")"
make -s
# the driver's threads (tsan.supp)
export TSAN_OPTIONS="suppressions=$(pwd)/tsan.supp${TSAN_OPTIONS:+ $TSAN_OPTIONS}"
export LSAN_OPTIONS="suppressions=$(pwd)/lsan.supp${LSAN_OPTIONS:+:$LSAN_OPTIONS}"
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
if [ -n "$VN_VALIDATE" ]; then
	out=$(VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation $RUN ./upscaler_test${EXE:-} variant.spv 2>&1) || { echo "$out"; exit 1; }
	echo "$out" | grep -v "^VUID\|Validation" || true
	errors=$(echo "$out" | grep -c "Validation Error" || true)
	echo "validation errors: $errors"
	[ "$errors" = 0 ] || { echo "$out" | grep -A3 "Validation Error" | head -40; exit 1; }
else
	$RUN ./upscaler_test${EXE:-} variant.spv
fi
if command -v spirv-val >/dev/null 2>&1; then
	spirv-val --target-env vulkan1.1 variant.spv || { echo "FAIL: the motion variant is not valid SPIR-V"; exit 1; }
	echo "spirv-val: the motion variant is valid"
elif [ -n "$VN_REQUIRE_DEVICE" ]; then
	echo "FAIL: VN_REQUIRE_DEVICE is set but spirv-val is not installed"
	exit 1
fi
rm -f variant.spv
