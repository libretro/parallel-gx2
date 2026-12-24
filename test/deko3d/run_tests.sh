#!/bin/sh
# The deko3d renderer's C89 layers on a host deko3d (dk_layers_test.c).
# DEKO3D_INCLUDE names where deko3d.h is; SANITIZER=address,undefined for
# the sanitizer run.
set -e
cd "$(dirname "$0")"
make -s
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./dk_layers_test${EXE:-}
