#!/bin/sh
# The G.721 codec and the Xbox 360 portal's framing. RUNNER prefixes the
# test (wine for a MinGW build).
set -e
cd "$(dirname "$0")"
make -s
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./g721_test${EXE:-}
