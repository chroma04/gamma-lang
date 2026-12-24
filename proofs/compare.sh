#!/bin/sh
# Compares the machine of the proof with Gamma: runs random core programs on both (see
# Compare.lean). Usage: proofs/compare.sh [-n COUNT] [-s SEED] [-j JOBS]
# Needs `lake`, and the compiler: $GAMMA, or target/bootstrap/gamma.
set -eu
cd "$(dirname "$0")"
count=200 seed=1 jobs=$(getconf _NPROCESSORS_ONLN)
while getopts n:s:j: o; do
    case $o in n) count=$OPTARG ;; s) seed=$OPTARG ;; j) jobs=$OPTARG ;; *) exit 2 ;; esac
done
GAMMA=${GAMMA:-$PWD/../target/bootstrap/gamma}
export GAMMA
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
lake build compare
lake exe compare "$dir" "$seed" "$count"
echo "programs that ran each kind of step:"
sed -s -n '2s,^// ran: ,,p' "$dir"/*.gm | tr ' ' '\n' | sort | uniq -c
# One program: prints `ok` or what differed, for the interpreter and a Safe build.
cat > "$dir/one.sh" <<'EOF'
f=$1
want=$(sed -n '1s,^// ,,p' "$f")
for how in interp safe; do
    if [ $how = interp ]; then
        timeout 60 "$GAMMA" run --backend=interp "$f" > "$f.out" 2>&1 || true
    elif "$GAMMA" build --mode=safe "$f" -o "$f.exe" > "$f.out" 2>&1; then
        timeout 60 "$f.exe" > "$f.out" 2>&1 || true
        rm -f "$f.exe"
    fi
    case $want in
        "value "*) text=$want ;;
        "trap: trap") text="trap: the program's" ;;
        "trap: an exit left"*) text="trap: an exit left a deferred statement" ;;
        "trap: a continuation consumed twice") text="trap: this continuation was already consumed" ;;
        "trap: a continuation of another"*) text="trap: a continuation can be consumed only by" ;;
        "trap: \`with\` completed"*) text="trap: with completed while" ;;
        "trap: a \`ctl\` operation"*) text="trap: a \`ctl\` operation was performed while a fiber was being discarded" ;;
        # The machine gives up here, and Gamma goes on (README.md).
        "trap: a cancellation suspended") text= ;;
        # Only Safe builds promise to catch these.
        "trap: dangling pointer" | "trap: not a live allocation")
            if [ $how = safe ]; then text="trap: "; else text=; fi ;;
        *) text="(nothing: the machine is stuck)" ;;
    esac
    whole=
    case $want in "value "*) whole=-x ;; esac
    if grep -qF $whole -- "$text" "$f.out" && ! grep -q '^error' "$f.out"; then
        echo "ok $how ${want%% [0-9]*}"
    else
        echo "DIFFERS $how $f"
        echo "  the machine: $want"
        sed 's/^/  gamma: /' "$f.out" | head -n 12
        cat "$f"
    fi
done
EOF
find "$dir" -name '*.gm' | sort | xargs -P "$jobs" -n 1 sh "$dir/one.sh" > "$dir/log"
grep '^ok' "$dir/log" | sort | uniq -c
if grep -q '^DIFFERS' "$dir/log"; then
    grep -v '^ok' "$dir/log"
    echo "$(grep -c '^DIFFERS' "$dir/log") runs differ from the machine"
    exit 1
fi
