#!/bin/sh
# Tests the sqlite and yaml modules in Safe builds with SQLite and libyaml built with
# AddressSanitizer, which then checks what the C code does with memory as Safe mode checks
# what the Gamma code does:
#
#     tools/test-asan.sh [DIR]
#
# The libraries are built in DIR (default: a new temporary directory) from the sources of the
# distribution's packages, and only if DIR does not have them yet. Needs a Debian or Ubuntu
# system with gcc (or the C compiler that CC names) and its AddressSanitizer, and tclsh,
# with which SQLite makes its source file.
set -eu

cd "$(dirname "$0")/.."
gamma=${GAMMA:-gamma}
cc=${CC:-gcc}
asan="-fsanitize=address -fno-omit-frame-pointer"
if [ $# -gt 0 ]; then
    mkdir -p "$1"
    dir=$(cd "$1" && pwd)
else
    dir=$(mktemp -d)
    trap 'rm -rf "$dir"' EXIT
fi

if [ ! -f "$dir/lib/libsqlite3.so" ] || [ ! -f "$dir/lib/libyaml.so" ]; then
    # The package sources, with lists of their own: the system's configuration stays as it is.
    mkdir -p "$dir/lib" "$dir/src" "$dir/apt/parts" "$dir/apt/lists/partial"
    . /etc/os-release
    # shellcheck disable=SC2154 # set by os-release
    uri=http://deb.debian.org/debian
    [ "$ID" != ubuntu ] || uri=http://archive.ubuntu.com/ubuntu
    keyring=/usr/share/keyrings/$ID-archive-keyring.gpg
    echo "deb-src [signed-by=$keyring] $uri $VERSION_CODENAME main" > "$dir/apt/parts/src.list"
    apt() {
        apt-get -q -o Dir::Etc::sourcelist=/dev/null -o Dir::Etc::sourceparts="$dir/apt/parts" \
            -o Dir::State::lists="$dir/apt/lists" -o APT::Sandbox::User="$(id -un)" "$@"
    }
    apt update
    (cd "$dir/src" && apt source --download-only sqlite3 libyaml)
    mkdir -p "$dir/src/sqlite" "$dir/src/yaml"
    tar -xf "$dir"/src/sqlite3_*.orig.tar.* -C "$dir/src/sqlite" --strip-components=1
    tar -xf "$dir"/src/libyaml_*.orig.tar.* -C "$dir/src/yaml" --strip-components=1

    (
        cd "$dir/src/sqlite"
        ./configure > configure.log
        make sqlite3.c > make.log
        # shellcheck disable=SC2086 # flags
        "$cc" $asan -g1 -O1 -fPIC -shared -DSQLITE_ENABLE_COLUMN_METADATA -DSQLITE_ENABLE_FTS5 \
            -Wl,-soname,libsqlite3.so -o "$dir/lib/libsqlite3.so" sqlite3.c -lm
    )
    # shellcheck disable=SC2086 # flags
    "$cc" $asan -g1 -O1 -fPIC -shared -I"$dir/src/yaml/include" -DYAML_VERSION_MAJOR=0 -DYAML_VERSION_MINOR=2 \
        -DYAML_VERSION_PATCH=5 -DYAML_VERSION_STRING='"0.2.5"' -Wl,-soname,libyaml.so \
        -o "$dir/lib/libyaml.so" "$dir"/src/yaml/src/*.c
fi

export CC="$cc" CFLAGS="$asan" LDFLAGS="-fsanitize=address -L$dir/lib -Wl,-rpath,$dir/lib"
for module in sqlite yaml; do
    "$gamma" test --mode=safe "$module"
done
