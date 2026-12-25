#!/bin/sh
# The expression evaluator, and it against Cemu's parser as it was. RUNNER
# prefixes the tests (wine for a MinGW build).
set -e
cd "$(dirname "$0")"
make -s
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./expr_test${EXE:-}
$RUN ./oracle_test${EXE:-}
