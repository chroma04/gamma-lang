# Module `std/regex`

[All modules](index.md)

Regular expressions in the syntax of RE2 (and of Go's `regexp`), matched in time
linear in the length of the text: no pattern makes matching slow.

```gamma test
regex :: import "std/regex"

test "find, capture and replace" {
    re := ok(regex.compile("(?P<key>\\w+)=(\\d+)"));
    defer re.deinit();
    m := re.find("x a=1 b=22")?;
    expect_eq((m.start, m.end), (2, 5));

    groups: [3]?regex.Match = [3]?regex.Match(..null);
    expect(re.captures("b=22", groups[..]));
    expect_eq(groups[1]?.text("b=22"), "b");
    expect_eq(groups[2]?.text("b=22"), "22");

    n := 0;
    for _ in re.matches("a=1 b=2 c") { n += 1 }
    expect_eq(n, 2);

    out := list(u8);
    defer out.deinit();
    re.replace_all("a=1 b=2", "${key}:$2", &out);
    expect_eq(out.items, "a:1 b:2");
    expect(regex.compile("a(b") is !.Syntax(_))
}
```

**Syntax.** Literal characters; `.` (any character but a line feed); character classes
`[abc]`, `[^a-z]`, `[[:alpha:]]`; the classes `\d \w \s` and their complements
`\D \W \S` (ASCII, as in RE2); escapes `\n \t \r \f \v \a \x7f \x{263a}` and `\` before
any punctuation; anchors `^ $ \A \z` and word boundaries `\b \B`; groups `( )`,
non-capturing `(?: )` and named `(?P<name> )` or `(?<name> )`; alternation `|`; and
repetition `* + ? {n} {n,} {n,m}`, greedy, or lazy with a `?` after. Flags `i` (case
insensitive), `m` (`^` and `$` match at line breaks too) and `s` (`.` matches a line
feed) are set with `(?ims)` for the rest of the group or `(?i: )` for a part.

**Semantics.** Patterns and texts are UTF-8; `.` and classes match whole characters
(an ill-formed byte matches as U+FFFD), and offsets are byte offsets. Among the
matches starting at the leftmost position, the one a backtracking engine (Perl, PCRE)
would find is chosen: alternatives are tried left to right, greedy repetition prefers
more. Case-insensitive matching folds ASCII letters only, and `\w`, `\b` and the POSIX
classes are ASCII; Unicode classes (`\p{L}`) are not supported. Backreferences and
lookaround are not part of the syntax: they cannot be matched in linear time. As in
RE2, a repetition never takes an iteration that matches the empty string, so
`(a|)+` matches `aa` with the group capturing the last `a`, where Perl and Python
capture an empty string after it.

**Performance.** Most searches run on a DFA built lazily from the pattern, which looks
at each byte once: one pass forward finds where the leftmost match ends, a short pass
backward where it starts, and groups cost a further pass over the match only when they
are asked for (`captures`, a template with `$`). Patterns with anchors or word
boundaries, and texts with non-ASCII characters where the pattern could match one (by
`.` or a negated class), use a slower simulation of the pattern's automaton, still in
linear time.

A `Regex` keeps the memory matching needs, allocated when it is compiled, so matching
never allocates and takes the regex by pointer: one regex serves one thread at a time.

## Structs

### `Match`

```gamma
Match :: struct {
    pub start: usize,
    pub end: usize,
}
```

The part of a text that a match or a group covered: byte offsets `start..end`.

### `Regex`

```gamma
Regex :: struct {
    // private fields omitted
}
```

A compiled regular expression. It keeps the allocator it was compiled with, so it must
be released with `deinit`.

## Unions

### `Error`

```gamma
Error :: enum {
    Syntax(at: usize, what: string),
    TooBig,
}
```

Why a pattern did not compile.

Variants:

- `Syntax`: The pattern is malformed at this byte offset; `what` says how.
- `TooBig`: The compiled pattern would exceed the size limit (counted repetition such as
  `(a{100}){100}` multiplies it).

## Functions

### `text`

```gamma
text :: fn(m: Match, haystack: string) -> string
```

The covered text, from the text that was searched.

### `compile`

```gamma
compile :: fn(pattern: string) -> Error!Regex needs Alloc
```

Compiles `pattern`, using the current allocator for the regex.

### `deinit`

```gamma
#invalidates(re)
deinit :: fn(re: ^Regex)
```

Releases the regex's memory.

### `group_count`

```gamma
group_count :: fn(re: ^const Regex) -> usize
```

The number of capturing groups (not counting the whole match, group 0).

### `group_index`

```gamma
group_index :: fn(re: ^const Regex, name: string) -> ?usize
```

The number of the group named `name`, or null if there is none.

### `find`

```gamma
find :: fn(re: ^Regex, haystack: string, from: usize = 0) -> ?Match
```

The leftmost match in `haystack` at or after byte `from`, or null.

### `is_match`

```gamma
is_match :: fn(re: ^Regex, haystack: string) -> bool
```

Whether `haystack` contains a match.

### `captures`

```gamma
captures :: fn(re: ^Regex, haystack: string, groups: []?Match, from: usize = 0) -> bool
```

Finds the leftmost match in `haystack` at or after byte `from` and stores the span of
each group in `groups`, as many as it holds: `groups[0]` is the whole match, `groups[k]`
group k, null for a group that did not take part or does not exist. Returns whether
there was a match.

### `matches`

```gamma
matches :: fn(re: ^Regex, haystack: string) needs Yield(Match)
```

The successive non-overlapping matches in `haystack`, left to right. An empty match
right after the previous match is skipped, as in RE2 and Go: `a*` in "baaac" matches
"" at 0, "aaa" at 1 and "" at 5.

### `replace_all`

```gamma
replace_all :: fn(re: ^Regex, haystack: string, template: string, out: ^List(u8)) needs Alloc
```

Appends `text` to `out` with every match replaced by `template`, in which `$1` or
`${1}` stands for group 1, `${name}` for a named group, `$0` for the whole match and
`$$` for a dollar sign. A group that did not take part, or does not exist, is empty.
