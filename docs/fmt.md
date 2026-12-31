# `gamma fmt`

`gamma fmt` rewrites Gamma source files in one style. The style has no options, and it
leaves no choice to the author either: the formatter decides every line break, indentation
and space from the syntax of the program, so two files with the same syntax tree and the same
comments come out the same, however they were typed.

```
gamma fmt file.gm             # format a file in place
gamma fmt .                   # every .gm file below a directory
gamma fmt --check .           # list the files that would change; exit status 1 if there are any
gamma fmt -                   # format standard input to standard output
```

A directory is searched without its hidden directories and without a package's `target`. A
file with a syntax error is not changed, and the error is reported. Formatting never changes
what a program means: the result is parsed again before anything is written, and must have the
same tokens, syntax tree and comments.

## What is kept

- **Comments**, each before the same token as in the source.
- **Blank lines** between statements, members and declarations, at most one in a row. There is
  always one around a declaration that takes several lines, and never one just inside brackets.
- **The spelling of literals**: `0xFF`, `1_000` and raw strings stay as they are.
- **Which of two constructs you wrote**: `=> e` and `{ e }`, or parentheses that are not needed.
  `gamma lint` has opinions about some of these.

## The layout

Lines are up to 100 characters wide, and each level is indented by four spaces. What fits on
one line goes there, except as follows.

**Lists** (arguments, parameters, fields, elements) are on one line, or have every item on a
line of its own and a `,` after the last. Short elements of arrays, tuples and enums without
payloads fill the lines instead, and so do short arguments after a format string. A call or a
block that is the last argument may break in place of the list around it:

```gamma fragment
connect(address, fn(c: ^Connection) {
    c.send(greeting);
    c.flush()
})
```

**Blocks** are on one line if they hold one statement without a block or loop in it:
`if done { return }`. The body of a function of the module, or of a `test`, always has lines of
its own, and so does an `if` with more than two branches in braces.

**Declarations of types** have a line for each field, variant or operation as soon as there are
two, unless the type is an enum of names only. **Arms** of a `match` always have their own lines.

**Operators** of a long expression begin its lines, one operand on each. When a condition takes
several lines, the `{` after it is on a line of its own, so that the body stands apart:

```gamma fragment
if token.kind is .Ident
    and token.text.len <= limit
    and not keywords.contains(token.text)
{
    names.push(token.text)
}
```

**A choice** `if c => a else b` that is too long has a line for each branch, and **three or more
calls** in a chain have one for each call. A body after `=>` moves to the next line if it fits
only there.

**Separators** that may be left out are written one way: no `;` after the last statement or after
a statement's `}`, and a `,` after the last item only where the bracket is on the next line.

**Comments** at the ends of lines that follow each other start in the same column. Nothing else
is aligned.

## When you know better

Two comments change the layout of what follows them. Both go on a line of their own.

**`// fmt: grid N`**, first in the brackets of a list, puts `N` items on each line, in columns. Use
it where the rows mean something that the formatter cannot know, as in a matrix or a table of
opcodes:

```gamma fragment
IDENTITY :: [_]f64(
    // fmt: grid 3
    1, 0, 0,
    0, 1, 0,
    0, 0, 1,
)
```

Numbers are aligned on the right, other items on the left. Each item must fit on one line. The
rows are counted from the first item, so a list whose length changes is laid out again.

**`// fmt: skip`**, before a declaration, a statement, a field, an arm or an item of a list, leaves
it as it is. Only its indentation as a whole is adjusted.

```gamma fragment
// fmt: skip
SPRITE :: [_]string(
    "..##..",
    ".#..#.",
    "..##..",  );
```

A comment that starts with `// fmt:` and is neither of these, or stands where it has no effect,
is an error, so a misspelled one is noticed.
