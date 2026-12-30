#!/bin/sh
# Lists the library's modules: every directory holding .gm files, outside tools/ and examples/.
cd "$(dirname "$0")/.."
find . -name '*.gm' -not -path './tools/*' -not -path './.gamma/*' -not -path './examples/*' \
    | sed 's|^\./||; s|/[^/]*$||' | sort -u
