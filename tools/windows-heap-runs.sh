#!/usr/bin/env bash
# Runs the tests of C's heap in Safe builds on Windows (tests/conformance/safe/c_heap*windows.gm)
# many times each, since where the heap puts blocks differs from run to run. Prints what differs
# from the expected output; for a run that is still going after 20 seconds, the stacks of its
# threads, and the stack where it reports an overflow (with gdb).
#
# usage: tools/windows-heap-runs.sh GAMMA RUNS
set -u
gamma=$1 runs=$2
export GAMMA_STD="$PWD/lib/std" GAMMA_RUNTIME="$PWD/runtime"
out=target/heap-runs
mkdir -p "$out"
failed=0
for src in tests/conformance/safe/c_heap*windows.gm; do
    name=$(basename "$src" .gm)
    exe=$out/$name.exe
    "$gamma" build --mode=safe -g "$src" -o "$exe" || exit 1
    want=$(sed -n 's|^//! exit: ||p' "$src")
    bad=0
    for ((i = 1; i <= runs; i++)); do
        "$exe" > "$out/$name.out" 2> "$out/$name.err" &
        pid=$!
        for ((t = 0; t < 200; t++)); do
            kill -0 $pid 2> /dev/null || break
            sleep 0.1
        done
        if kill -0 $pid 2> /dev/null && [ $bad = 0 ] && command -v gdb > /dev/null; then
            echo "$name: run $i is slow"
            timeout 300 gdb -p "$(cat "/proc/$pid/winpid")" -batch -ex 'set pagination off' \
                -ex 'thread apply all bt 40' -ex 'handle SIGSEGV nostop noprint pass' \
                -ex 'break gm_stack_overflow' -ex continue -ex 'bt 60' -ex 'bt -20' 2>&1 | tail -n 250
        fi
        wait $pid
        code=$?
        if [ $code != "${want:-0}" ] || ! diff --strip-trailing-cr "tests/conformance/safe/$name.stdout" "$out/$name.out"; then
            echo "$name: run $i failed (exit status $code)"
            cat "$out/$name.err"
            bad=$((bad + 1))
            [ $bad -lt 3 ] || break
        fi
    done
    echo "$name: $bad runs failed"
    [ $bad = 0 ] || failed=1
done
exit $failed
