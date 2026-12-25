#!/bin/sh
# Fails where a renderer's teardown frees what is used after it:
#  - a rendertarget_deleteCachedFBO that deletes the FBO it is given:
#    LatteMRT::DeleteCachedFBO deletes it after the call, so it was freed
#    twice (the Direct3D and deko3d renderers did, and the title's teardown
#    faulted on the freed object);
#  - a Shutdown that frees the device: Latte_TeardownGpuState unloads the
#    texture cache after it, whose textures free their views and memory
#    through the device (Direct3D 12 faulted on the null device). The
#    device goes in the destructor.
cd "$(dirname "$0")/.." || exit 2
status=0
files=$(grep -rlE '::rendertarget_deleteCachedFBO[[:space:]]*\(' src --include='*.cpp')
if [ -z "$files" ]; then
	echo "no rendertarget_deleteCachedFBO found"
	exit 2
fi
if ! grep -qE '^[[:space:]]*delete cfbo;' src/Cafe/HW/Latte/Core/LatteRenderTarget.cpp; then
	echo "LatteMRT::DeleteCachedFBO no longer deletes the FBO: update this check"
	exit 2
fi
# the lines of each body of NAME (a C++ method) holding WORD
body_has()
{
	awk -v name="$1" -v word="$2" '
		$0 ~ ("::" name "[ \t]*\\(") && $0 !~ /;[ \t]*$/ { inside = 1; depth = 0; opened = 0 }
		inside {
			line = $0
			sub(/\/\/.*/, "", line)
			if (line ~ ("(^|[^A-Za-z0-9_])" word "([^A-Za-z0-9_]|$)"))
				print FILENAME ":" FNR ": " $0
			n = split(line, ch, "")
			for (i = 1; i <= n; i++)
			{
				if (ch[i] == "{") { depth++; opened = 1 }
				else if (ch[i] == "}") depth--
			}
			if (opened && depth == 0)
				inside = 0
		}' "$3"
}
for f in $files; do
	found=$(body_has rendertarget_deleteCachedFBO delete "$f")
	if [ -n "$found" ]; then
		echo "rendertarget_deleteCachedFBO deletes the FBO LatteMRT::DeleteCachedFBO deletes after it:"
		echo "$found"
		status=1
	fi
done
shutdowns=0
for f in src/Cafe/HW/Latte/Renderer/D3D11/RendererD3D11.cpp src/Cafe/HW/Latte/Renderer/D3D12/RendererD3D12.cpp \
	src/Cafe/HW/Latte/Renderer/Deko3D/RendererDeko3D.cpp; do
	if ! grep -qE '::Shutdown[[:space:]]*\(' "$f" || ! grep -qE '(d3d11|d3d12|dk)_device_free' "$f"; then
		echo "$f: no Shutdown or no device free: update this check"
		exit 2
	fi
	shutdowns=$((shutdowns + 1))
	found=$(body_has Shutdown '(d3d11|d3d12|dk)_device_free' "$f")
	if [ -n "$found" ]; then
		echo "Shutdown frees the device the texture cache's unload uses after it:"
		echo "$found"
		status=1
	fi
done
[ $status -eq 0 ] && echo "ok: $(echo "$files" | wc -l | tr -d ' ') renderers leave the FBO to LatteMRT::DeleteCachedFBO, $shutdowns keep the device past Shutdown"
exit $status
