#!/bin/sh
# Runs every module's tests and doc examples, and checks the conventions of AGENTS.md.
# usage: tools/test.sh [MODULE_DIR...]   (default: every module)
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
gamma=${GAMMA:-gamma}
cd "$root"
if [ $# -eq 0 ]; then
    set -- $(tools/modules.sh)
fi
fail=""
for mod in "$@"; do
    printf '== %s\n' "$mod"
    if ! "$gamma" test "$mod" ${GAMMA_TEST_FLAGS:-}; then
        fail="$fail $mod"
    fi
done
tools/doctest.sh "$@" || fail="$fail (doc examples)"
tools/check-conventions.sh || fail="$fail (conventions)"
if [ -n "$fail" ]; then
    echo "failed:$fail"
    exit 1
fi
echo "all passed"
