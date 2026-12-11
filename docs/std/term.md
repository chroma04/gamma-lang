# Module `std/term`

[All modules](index.md)

Terminal text styles (colors, bold, underline, …) and basic cursor and screen control,
as ANSI escape sequences (ECMA-48 SGR and CSI), which every current terminal accepts.

```gamma
term :: import "std/term"

main :: fn() needs Env + Err + Out {
    p := term.painter();                        // colors only on a terminal
    p.print(term.Style(fg: .Green, bold: true), "ok");
    print(" 3 tests passed\n");
    e := term.error_painter();                  // standard error may go elsewhere
    e.eprint(term.Style(fg: .Yellow), "warning: {} skipped\n", 1)
}
```

Whether to use color is the program's choice. `painter()` and `error_painter()` make the
usual one for standard output and standard error: colors when the stream is a terminal
and the environment does not say otherwise (`color_enabled`), so that output redirected
to a file or a pipe stays plain. `term.Painter(enabled: flag)` makes any other, such as
one set by a `--color` option. A disabled painter prints the same text without escape
sequences. The lower-level functions (`write_sgr`, `sgr`, `RESET`, `move_to`, …) give the
sequences themselves for output of your own; `Out.terminal()` gives the size of the
terminal, for output that fits it.

## Structs

### `Style`

```gamma
Style :: struct {
    pub fg: ?Color = null,
    pub bg: ?Color = null,
    pub bold: bool = false,
    pub dim: bool = false,
    pub italic: bool = false,
    pub underline: bool = false,
    pub inverse: bool = false,
    pub strike: bool = false,
}
```

How text looks: colors (`null` keeps the terminal's) and attributes. `Style()` is plain
text.

### `Painter`

```gamma
Painter :: struct {
    pub enabled: bool,
}
```

Prints styled text, or plain text when disabled.

## Unions

### `Color`

```gamma
Color :: enum {
    Black,
    Red,
    Green,
    Yellow,
    Blue,
    Magenta,
    Cyan,
    White,
    BrightBlack,
    BrightRed,
    BrightGreen,
    BrightYellow,
    BrightBlue,
    BrightMagenta,
    BrightCyan,
    BrightWhite,
    Index(u8),
    Rgb(r: u8, g: u8, b: u8),
}
```

A color. The first sixteen are the terminal's palette, which users configure, so they
suit any theme; `Index` is one of the 256 colors of the extended palette and `Rgb` a
24-bit color, which most terminals but not all support.

## Constants

### `RESET`

```gamma
RESET :: "\x1b[0m"
```

The sequence that returns to plain text.

### `SGR_MAX`

```gamma
SGR_MAX :: 64
```

The longest sequence `sgr` writes: the size of a buffer that always suffices.

### `CLEAR_SCREEN`

```gamma
CLEAR_SCREEN :: "\x1b[2J"
```

Clears the whole screen (the cursor does not move).

### `CLEAR_LINE`

```gamma
CLEAR_LINE :: "\x1b[2K"
```

Clears the line the cursor is on.

### `HOME`

```gamma
HOME :: "\x1b[H"
```

Moves the cursor to the top left corner.

### `HIDE_CURSOR`

```gamma
HIDE_CURSOR :: "\x1b[?25l"
```

Hides the cursor, for drawing without flicker; show it again before exiting.

### `SHOW_CURSOR`

```gamma
SHOW_CURSOR :: "\x1b[?25h"
```

Shows the cursor.

## Functions

### `sgr`

```gamma
sgr :: fn(style: Style, buf: []u8) -> string
```

The SGR sequence that selects `style` from plain text, written into `buf` (which must
hold `SGR_MAX` bytes; a trap otherwise); the empty string for plain text.

### `write_sgr`

```gamma
write_sgr :: fn(out: ^List(u8), style: Style) needs Alloc
```

Appends the SGR sequence of `style` (as `sgr` gives it) to `out`.

### `color_enabled`

```gamma
color_enabled :: fn(terminal: bool) -> bool needs Env
```

Whether to color output that goes to a terminal (`terminal`) or elsewhere, by the common
conventions: if `FORCE_COLOR` or `CLICOLOR_FORCE` is set to something other than the
empty string or `0`, yes; otherwise not if `NO_COLOR` is set to anything but the empty
string (no-color.org), not if the output is not a terminal, and not if `TERM` is `dumb`.

### `painter`

```gamma
painter :: fn() -> Painter needs Env + Out
```

The usual painter for standard output: enabled if `color_enabled` says so for it.

### `error_painter`

```gamma
error_painter :: fn() -> Painter needs Env + Err
```

The usual painter for standard error, which is often a terminal when standard output is
not: enabled if `color_enabled` says so for it.

### `print`

```gamma
print :: fn(A: type, p: Painter, style: Style, const template: string, args: ..A) needs Out
```

Prints formatted text, as `print` does, in `style`. The style ends with the text (a
trailing newline is inside it, which terminals handle well).

### `eprint`

```gamma
eprint :: fn(A: type, p: Painter, style: Style, const template: string, args: ..A) needs Err
```

As `print`, to standard error.

### `write`

```gamma
write :: fn(A: type, p: Painter, out: ^List(u8), style: Style, const template: string, args: ..A) needs Alloc
```

Appends formatted text in `style` to `out`.

### `move_to`

```gamma
move_to :: fn(row, column: u32) needs Out
```

Moves the cursor to `row` and `column`, counted from 1 at the top left.

### `move_by`

```gamma
move_by :: fn(rows, columns: i32) needs Out
```

Moves the cursor by `rows` (down if positive, up if negative) and `columns` (right if
positive, left if negative).
