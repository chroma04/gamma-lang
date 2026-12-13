#!/bin/bash
# Compares the interpreter without and with the prototype JIT (GAMMA_JIT=1) against the C
# back end, best of 3 wall-clock runs each:
#
#     bench/jit/run.sh BASE_GAMMA JIT_GAMMA
#
# BASE_GAMMA is a compiler built from main, JIT_GAMMA one built from this branch. Prints one
# line per program: base interpreter, branch interpreter, branch with the JIT, C Checked,
# C Fast (-march=native), and whether the outputs agree. PROGRAMS="fib sieve" runs only
# those programs of this directory.
set -u
B=${1:?base gamma}
G=${2:?jit gamma}
root=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
best() { # OUT CMD...: best of 3 wall seconds, output to OUT
    out=$1; shift; b=999
    for _ in 1 2 3; do
        s=$(date +%s.%N); "$@" > "$out"; e=$(date +%s.%N)
        t=$(echo "$e - $s" | bc); b=$(echo "if ($t < $b) $t else $b" | bc)
    done
    printf "%.3f" "$b"
}
row() { # NAME FILE ARGS...
    n=$1; f=$2; shift 2
    "$B" build "$f" -o "$work/c_$n" --mode=checked > /dev/null 2>&1
    CFLAGS=-march=native "$B" build "$f" -o "$work/f_$n" --mode=fast > /dev/null 2>&1
    m=$(unset GAMMA_JIT; best "$work/o_m" "$B" run --backend=interp "$f" "$@")
    i=$(unset GAMMA_JIT; best "$work/o_i" "$G" run --backend=interp "$f" "$@")
    j=$(export GAMMA_JIT=1; best "$work/o_j" "$G" run --backend=interp "$f" "$@")
    c=$(best "$work/o_c" "$work/c_$n" "$@")
    d=$(best "$work/o_f" "$work/f_$n" "$@")
    ok=$(cmp -s "$work/o_m" "$work/o_i" && cmp -s "$work/o_m" "$work/o_j" && cmp -s "$work/o_m" "$work/o_c" && echo same || echo DIFF)
    echo "$n $m $i $j $c $d $ok"
}
game=$root/bench/game
[ -n "${PROGRAMS:-}" ] || row binarytrees "$game/binarytrees.gm" 14
[ -n "${PROGRAMS:-}" ] || row fannkuch "$game/fannkuchredux.gm" 9
[ -n "${PROGRAMS:-}" ] || row spectralnorm "$game/spectralnorm.gm" 400
[ -n "${PROGRAMS:-}" ] || row mandelbrot "$game/mandelbrot.gm" 1000
[ -n "${PROGRAMS:-}" ] || row nbody "$game/nbody.gm" 200000
for b in ${PROGRAMS:-fib intloop floatloop sieve structs}; do row "$b" "$root/bench/jit/$b.gm"; done
