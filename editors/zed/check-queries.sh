#!/usr/bin/env bash
# Runs every query of the Zed extension against the Gamma sources in the repository
# with the tree-sitter CLI. A query that names a node type or a field the grammar does
# not have is an error. Run `npm ci` in ../tree-sitter-gamma first.
#
# Zed builds the grammar at the commit `rev` in extension.toml, not the one in the
# working tree, so the script first checks that the parser at that commit is the
# working tree's: otherwise the queries are checked against a grammar Zed never sees.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

rev=$(sed -n 's/^rev = "\([0-9a-f]*\)"$/\1/p' "$here/extension.toml")
if [ -z "$rev" ]; then
  echo "FAIL extension.toml: no commit hash in [grammars.gamma] rev" >&2
  exit 1
fi
if ! git -C "$root" cat-file -e "$rev^{commit}" 2>/dev/null; then
  git -C "$root" fetch --quiet --depth=1 origin "$rev"
fi
if ! git -C "$root" diff --quiet "$rev" -- editors/tree-sitter-gamma/src; then
  echo "FAIL extension.toml: the grammar at rev $rev is not the working tree's;" >&2
  echo "     set rev to a pushed commit whose editors/tree-sitter-gamma/src is current" >&2
  exit 1
fi
echo "ok   grammar rev ${rev:0:12}"

cd "$root/editors/tree-sitter-gamma"
sources=("$root"/examples/*.gm)
while IFS= read -r f; do sources+=("$f"); done < <(find "$root/lib/std" -name '*.gm' | sort)

fail=0
count=0
for q in "$here"/languages/gamma/*.scm; do
  count=$((count + 1))
  if npx tree-sitter query "$q" "${sources[@]}" > /dev/null; then
    echo "ok   $(basename "$q")"
  else
    echo "FAIL $(basename "$q")" >&2
    fail=1
  fi
done
echo "$count queries checked against ${#sources[@]} files"
exit $fail
