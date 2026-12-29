#!/bin/sh
# Checks the examples in doc comments: each ```gamma test block must pass `gamma test`,
# and each ```gamma block must pass `gamma check`.
# usage: tools/doctest.sh [MODULE_DIR...]   (default: every module)
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
gamma=${GAMMA:-gamma}
# It runs in another directory below.
case $gamma in
    /*) ;;
    */*) gamma=$PWD/$gamma ;;
esac
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
printf '[package]\nname = "doctest"\n\n[dependencies]\netc = { path = "%s", foreign = true }\n' "$root" > "$work/gamma.toml"

if [ $# -eq 0 ]; then
    set -- $(cd "$root" && "$root/tools/modules.sh")
fi
fail=0
count=0
for mod in "$@"; do
    for f in "$root/$mod"/*.gm; do
        [ -e "$f" ] || continue
        rm -f "$work"/ex_*.gm
        awk -v dir="$work" '
            /^[ \t]*\/\/[\/!] ```gamma( test)?[ \t]*$/ {
                n++; kind = ($0 ~ /test/) ? "test" : "check";
                out = sprintf("%s/ex_%03d_%s.gm", dir, n, kind); inb = 1; next
            }
            inb && /^[ \t]*\/\/[\/!] ```[ \t]*$/ { inb = 0; close(out); next }
            inb { line = $0; sub(/^[ \t]*\/\/[\/!] ?/, "", line); print line > out }
        ' "$f"
        for ex in "$work"/ex_*.gm; do
            [ -e "$ex" ] || continue
            count=$((count + 1))
            case "$ex" in
                *_test.gm) cmd=test ;;
                *) cmd=check ;;
            esac
            if ! out=$(cd "$work" && "$gamma" "$cmd" "$ex" 2>&1); then
                echo "FAIL: example $(basename "$ex") in ${f#$root/}"
                echo "$out" | sed 's/^/    /'
                fail=$((fail + 1))
            fi
        done
    done
done
echo "doc examples: $count checked, $fail failed"
[ "$fail" -eq 0 ]
