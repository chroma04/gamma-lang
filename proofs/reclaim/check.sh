#!/bin/sh
# Checks the model of how Safe builds reclaim memory (Reclaim.tla) with TLC, on a few small
# groups of threads and objects, and that TLC finds a fault when a part of the protocol is
# left out. Usage: proofs/reclaim/check.sh
# Needs Java and TLA+'s tools: $TLA2TOOLS, the path of tla2tools.jar.
set -eu
cd "$(dirname "$0")"
: "${TLA2TOOLS:?set it to the path of tla2tools.jar (README.md)}"
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
all='{"access", "call", "free", "end", "poll", "exit"}'

# model NAME EXPECT DEFINITIONS: `EXPECT` is `ok`, or `fault` if TLC must find one. The
# definitions give the constants of Reclaim.tla that differ from those here.
model() {
    mkdir "$dir/$1"
    cp Memory.tla Reclaim.tla "$dir/$1"
    echo "$2" > "$dir/$1/expect"
    {
        echo '---- MODULE Case ----'
        echo 'EXTENDS Reclaim'
        for c in c_threads='{"a", "b"}' c_cthreads='{}' c_heap='{}' c_local='{}' c_owner='<<>>' \
            c_ops='[t \in Threads |-> 2]' c_can="[t \\in Threads |-> $all]" c_maxgen=2 c_without='{}'; do
            name=${c%%=*}
            echo "$3" | grep "^$name ==" || echo "$name == ${c#*=}"
        done
        echo '===='
    } > "$dir/$1/Case.tla"
    cat > "$dir/$1/Case.cfg" <<'END'
SPECIFICATION Spec
VIEW Same
CHECK_DEADLOCK FALSE
CONSTANTS
    Main = "a"
    Threads <- c_threads
    CThreads <- c_cthreads
    Heap <- c_heap
    Local <- c_local
    Owner <- c_owner
    Ops <- c_ops
    Can <- c_can
    MaxGen <- c_maxgen
    Without <- c_without
END
}

block='c_heap == {"h"}'
frame='c_local == {"l"}
c_owner == "l" :> "a"'

model block ok "$block"
model block-c-thread ok "$block
c_cthreads == {\"b\"}"
model local ok "$frame
c_maxgen == 3
c_ops == \"a\" :> 3 @@ \"b\" :> 2"
model local-c-thread ok "$frame
c_cthreads == {\"b\"}"
# Each thread waits for the other.
two='c_local == {"l", "k"}
c_owner == "l" :> "a" @@ "k" :> "b"'
model two-locals ok "$two
c_ops == [t \\in Threads |-> 1]"
model two-locals-call ok "$two
c_can == [t \\in Threads |-> {\"call\", \"end\"}]
c_maxgen == 1"
# One uses, one frees, and one goes by, which may adopt what the second has left.
three="$block
c_threads == {\"a\", \"b\", \"c\"}"
model three-threads ok "$three
c_ops == [t \\in Threads |-> 1]
c_can == \"a\" :> {\"access\"} @@ \"b\" :> {\"free\"} @@ \"c\" :> {\"poll\"}"
model three-threads-adopt ok "$three
c_ops == \"a\" :> 1 @@ \"b\" :> 2 @@ \"c\" :> 1
c_can == \"a\" :> {\"access\"} @@ \"b\" :> {\"free\", \"exit\"} @@ \"c\" :> {\"poll\"}"
model without-wait fault "$block
c_without == {\"wait\"}"
model without-pins fault "$block
c_without == {\"pins\"}"
model without-online-fence fault "$block
c_without == {\"online fence\"}"
model without-online-release fault "$block
c_without == {\"online release\"}"
model without-test-of-freed fault "$block
c_without == {\"test of freed\"}"
model without-shared-mark fault "$frame
c_without == {\"shared mark\"}"

cat > "$dir/one.sh" <<'EOF2'
cd "$1"
code=0
java -Djava.io.tmpdir="$1" -XX:+UseSerialGC -Xmx2g -cp "$TLA2TOOLS" tlc2.TLC -workers 1 -metadir states Case > log 2>&1 || code=$?
found=$(sed -n 's/^<<"\(.*\)", "[a-z]*", "[a-z]*">>$/\1/p' log | head -n 1)
case "$(cat expect) $code" in
    "ok 0") echo "ok ${1##*/}: $(sed -n 's/.*generated, \([0-9]*\) distinct.*/\1/p' log | tail -n 1) states" ;;
    fault*) [ -n "$found" ] && echo "ok ${1##*/}: $found" || { echo "FAILED ${1##*/}: no fault found"; tail -n 5 log; } ;;
    *) echo "FAILED ${1##*/}"; cat log ;;
esac
EOF2
export TLA2TOOLS
find "$dir" -mindepth 1 -maxdepth 1 -type d | sort | xargs -P "$(getconf _NPROCESSORS_ONLN)" -n 1 sh "$dir/one.sh" | tee "$dir/log"
! grep -q '^FAILED' "$dir/log"
