#!/bin/sh
# Checks an installed gamma (the contents of a release archive, unpacked):
#
#     tools/smoke-release.sh <path to the installed bin/gamma>
#
# It starts gamma through PATH from an unrelated directory, without GAMMA_STD,
# GAMMA_CORE or GAMMA_RUNTIME, so that everything it needs must be found from its own
# location: the libraries, the runtime and the documents in lib/gamma next to bin. It checks
# the version and that the specification and the primer are found, runs a program that
# imports `std/...` on the interpreter and through C, and builds an executable. The last two
# need a C compiler (cc, gcc or clang; MinGW-w64 on Windows).
set -eu

if [ $# -ne 1 ]; then
    echo "usage: $0 <installed gamma>" >&2
    exit 2
fi
exe=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
bin=$(dirname "$exe")
name=$(basename "$exe" .exe)

unset GAMMA_STD GAMMA_CORE GAMMA_RUNTIME
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cat > "$work/hello.gm" <<'EOF'
str :: import "std/str"

main :: fn() needs Out {
    print("{}\n", str.contains("gamma", "mm"))
}
EOF
cd "$work"
PATH="$bin:$PATH"
export PATH

# Windows prints \r\n.
run() { "$@" | tr -d '\r'; }
check() {
    got=$(run "$@")
    if [ "$got" != true ]; then
        echo "smoke test: \`$*\` printed '$got', expected 'true'" >&2
        exit 1
    fi
}

"$name" version
"$name" spec 10.2 | grep -q '^### 10.2 ' || { echo "smoke test: gamma spec 10.2 failed" >&2; exit 1; }
"$name" primer | grep -q '^# Gamma primer' || { echo "smoke test: gamma primer failed" >&2; exit 1; }
check "$name" run --backend=interp hello.gm
check "$name" run --backend=c hello.gm
if [ "$(uname -sm)" = "Linux x86_64" ]; then check "$name" run --backend=native hello.gm; fi
"$name" build hello.gm -o hello
check ./hello
echo "smoke test passed"
