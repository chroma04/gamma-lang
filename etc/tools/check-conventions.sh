#!/bin/sh
# Checks the conventions of AGENTS.md that no test would otherwise notice breaking:
#   - every module `<dir>/<name>.gm` exists and starts with a `//!` header;
#   - every top-level module has `<name>/<name>_test.gm`, a row in README.md's tables and
#     a mention in CHANGELOG.md;
#   - every module under a gathering module is tested by its parent's test file;
#   - native/etc_posix.c, compiled for every user, includes only portable C and POSIX
#     headers;
#   - every example under examples/ is its own package depending on the library, with
#     tests (CI runs them all).
# usage: tools/check-conventions.sh
set -eu
cd "$(dirname "$0")/.."
fail=0
problem() {
    echo "$1" >&2
    fail=1
}

for mod in $(tools/modules.sh); do
    name=${mod##*/}
    top=${mod%%/*}
    file=$mod/$name.gm
    if [ ! -f "$file" ]; then
        problem "$mod: no $file"
        continue
    fi
    head -n 1 "$file" | grep -q '^//!' || problem "$file: does not start with a //! header"
    if [ "$mod" = "$top" ]; then
        [ -f "$mod/${name}_test.gm" ] || problem "$mod: no tests in $mod/${name}_test.gm"
        grep -q "^| \`etc/$mod\` |" README.md || problem "$mod: no row in README.md's tables"
        grep -q "\`$mod\`" CHANGELOG.md || problem "$mod: not mentioned in CHANGELOG.md"
    elif [ ! -f "$mod/${name}_test.gm" ]; then
        grep -q "\\b$name\\." "$top/${top}_test.gm" ||
            problem "$mod: neither $mod/${name}_test.gm nor $top/${top}_test.gm tests it"
    fi
done

# The headers of ISO C and POSIX that every system the library supports has.
portable="assert ctype errno fcntl limits signal stdbool stddef stdint stdio stdlib string termios time unistd sys/ioctl sys/stat sys/time sys/types sys/utsname sys/wait"
for f in native/*.c; do
    for h in $(sed -n 's/^#include <\(.*\)\.h>.*/\1/p' "$f"); do
        case " $portable " in
            *" $h "*) ;;
            *) problem "$f: includes <$h.h>, which not every system has (native code is compiled for every user)" ;;
        esac
    done
done

for ex in examples/*/; do
    ex=${ex%/}
    grep -q 'etc = { path = "../..", foreign = true }' "$ex/gamma.toml" 2>/dev/null ||
        problem "$ex: gamma.toml does not depend on etc = { path = \"../..\", foreign = true }"
    ls "$ex"/*_test.gm > /dev/null 2>&1 || grep -qs '^test "' "$ex"/*.gm || problem "$ex: has no tests"
done

if [ "$fail" -ne 0 ]; then
    echo "conventions: see AGENTS.md" >&2
    exit 1
fi
echo "conventions: ok"
