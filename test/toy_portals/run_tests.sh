#!/bin/sh
# The emulated toy portals in C against their engines as they were. RUNNER
# prefixes the test (wine for a MinGW build).
set -e
cd "$(dirname "$0")"
make -s
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./portals_test${EXE:-}
