#!/bin/sh
# The host format a Latte surface format is held in and its decoder
# (latte_format_test.cpp): the choice Vulkan made before it moved to C
# (golden.txt), the surface format values, every decoder's texel size, and
# each component select as Vulkan's view adjusted it (selects.txt).
set -e
cd "$(dirname "$0")"
make -s
./latte_format_test golden.txt selects.txt
