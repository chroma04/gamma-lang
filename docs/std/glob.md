# Module `std/glob`

[All modules](index.md)

Glob patterns: the wildcards of shells (`*.txt`, `src/**/*.gm`), to match paths and to
find the files that match.

```gamma test
fs :: import "std/fs"
glob :: import "std/glob"

test "match names and find files" {
    expect(glob.matches("*.gm", "main.gm"))
    expect(glob.matches("src/**/*.{gm,md}", "src/a/b/notes.md"))
    expect(not glob.matches("*.gm", ".hidden.gm"))           // as in shells

    ok(fs.make_dir_all("src/util"))                         // tests use a memory file system
    for name in [_]string("src/main.gm", "src/util/str.gm", "src/util/str.md") { ok(fs.write_all(name, "x")) }
    found := list(string)
    defer {
        for p in found.items { free(p) }
        found.deinit()
    }
    for r in glob.glob("src/**/*.gm") { ok(found.push(ok(dupe(ok(r).path)))) }
    expect_eq(found.items.len, 2)
    expect_eq(found.items[0], "src/main.gm")                // in sorted order
    expect_eq(found.items[1], "src/util/str.gm")
}
```

**Patterns.** A pattern is a path whose components may hold wildcards:

  - `*` matches any run of characters within a component, `?` any one character;
  - `[abc]`, `[a-z]` match one character of a set, `[!a-z]` (or `[^a-z]`) one outside
    it; a `]` right after the `[` or the `!` belongs to the set;
  - `{a,b,c}` matches any of the alternatives, which may hold wildcards and nest, but
    not `/`;
  - `**` as a whole component matches any number of components, none included:
    `a/**/b` matches `a/b` and `a/x/y/b`;
  - `\` makes the next character literal.

A `[` or `{` without its closing bracket, and a `\` at the end, stand for themselves.
Characters are UTF-8; an ill-formed byte counts as one character. Matching is case
sensitive, and `/` is the only separator. As in shells, a name that starts with `.`
is matched only by a component that starts with a literal `.`, and `**` does not enter
such directories, unless `hidden` is true.

**Finding files.** `glob` yields the paths that match, reading only the directories
the pattern can reach (`src/*.gm` reads `src` alone). The order is fixed: the entries
of each directory in sorted (byte) order, depth first, and for `**` the matches in a
directory before those in its subdirectories. Paths are written as the pattern writes them (`src/a.gm`, `/etc/hosts`; a
relative pattern gives relative paths). `**` does not follow symbolic links to
directories, so a cycle of links cannot make it loop; other components do.

## Structs

### `Entry`

```gamma
Entry :: struct {
    pub path: string
    pub kind: fs.FileKind
}
```

A path that `glob` found, and what it is. `path` is valid until the next entry is
produced.

## Functions

### `matches`

```gamma
matches :: fn(pattern: string, path: string, hidden: bool = false) -> bool
```

Whether the path `path` matches `pattern` as a whole. The two are compared component
by component, so `a//b/` is the same path as `a/b`; an absolute pattern matches only an
absolute path and a relative one only a relative path.

### `glob`

```gamma
glob :: fn(pattern: string, hidden: bool = false) needs Yield(IoError!Entry) + Fs + Alloc
```

The paths that match `pattern`, in the order the module documentation gives. A
directory that cannot be read yields its error and the search goes on with the rest;
a directory that does not exist yields nothing. Running out of memory yields
`.NoSpace` and ends the search.
