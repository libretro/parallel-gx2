#!/bin/sh
# The stacks of the Switch's threads, with the C++ runtime outside and inside.
# RUNNER prefixes the test.
set -e
cd "$(dirname "$0")"
for static in 0 1; do
   make -s clean
   make -s STATIC=$static
   ${RUNNER:-} ./thread_stack_test
done
