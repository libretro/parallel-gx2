#!/bin/sh
# GX2 init arguments, invalidation and context restore in C against the C++ they replace. RUNNER prefixes the
# test (wine for a MinGW build).
set -e
cd "$(dirname "$0")"
make -s
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./gx2_sync_test${EXE:-}
