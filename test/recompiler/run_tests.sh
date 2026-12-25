#!/bin/sh
# The PPC recompiler against the interpreter. RUNNER prefixes the test (wine
# for a MinGW build); JOBS compiles that many files at once.
# For arm64: CC, CXX and a RUNNER for it, SWITCH=1 or 2 for that Switch's
# memory (Makefile), each kind of it in turn.
set -e
cd "$(dirname "$0")"
make -s -j"${JOBS:-2}"
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
if [ "${SWITCH:-0}" != 0 ]; then
   [ "$SWITCH" = 2 ] && alias=alias || alias=
   for kind in $alias dual single none; do
      SWITCH_JIT=$kind $RUN ./recompiler_test
   done
else
   $RUN ./recompiler_test${EXE:-}
fi
