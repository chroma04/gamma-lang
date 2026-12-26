# Syntax and notation

Gamma's syntax is built so that a reader can tell what text means without guessing and
without knowing which rule a compiler happened to choose. Where C's notation is a
well-known source of bugs, Gamma rejects the ambiguous text rather than giving it a
meaning (P4), and where two notations could do one job, it keeps one.

## Words for logic, sigils for shapes

`and`, `or`, `not`, `is` and `in` are words. `not`, `is` and `in` always give `bool`, and
`and` and `or` combine `bool`s and, in the same sense, values that may be absent or may have
failed (§7.8). A sigil tells one story about a value's shape across types, operators,
unwrapping and patterns (§B.2): `?` may be absent, `!` may have failed, `^` is a pointer.

The split pays for itself in several places at once:

- **Equality is the word `is`.** `=` is only assignment, so `if x = 0` cannot be written.
- **`!` is free to mean "failed".** It no longer means "not", so it can mean failure
  everywhere, and `?` and `!` each unwrap only their own type (§10.3).
- **`and` and `or` mean the same thing on every kind of value.** They say "if it succeeded,
  go on" and "if it failed, try this", for a `bool` as for an optional or a result, and they
  never turn one kind into another.
- **A word always gives `bool`.** So vectors compare lanes with methods (`v.lanes_eq(w)`),
  and `is` on vectors compares them whole (§5.6.2).
- **Binary `~` is exclusive-or**, since `^` is the pointer sigil, and pointers are far more
  common than XOR.

## Precedence errors instead of precedence rules

Mixing `and` with `or`, mixing different bitwise operators, or mixing shifts with arithmetic
requires parentheses, and comparisons do not chain (§7.3). These are the precedences
programmers most often misremember, so Gamma rejects the ambiguous text instead of choosing
a meaning for it. `x & 1 == 0` is not a trap in Gamma: it does not compile.

## Separators are written, not inferred

Newlines are whitespace; `;` sequences and `,` lists, everywhere (§2.8). A function body, a
parenthesized expression and a condition are sequences; arguments, fields, variants,
operations, clauses and arms are lists. No rule depends on where a line breaks, so a long
expression can be broken anywhere, and a line that begins with `.`, `-` or `(` never
silently joins or splits a statement.

## Text of several lines marks every line, and so do comments

A raw string of several lines starts each of them with `\\` (§2.5.4), as in Zig; one in
backticks ends on its line. With an opening and a closing delimiter, a line in the middle
does not show that it is text, the text has to leave the indentation of the code, and a
missing delimiter turns the rest of the file around. Unlike in Zig, the last line ends in a
line feed as the others do: nearly all such strings in Gamma's own code are texts of whole
lines. The token takes in its last line terminator, so a fix that puts a `;` after the
string puts it on the next line.

Comments have the same rule: `//` runs to the end of the line, and there is no `/* … */`
(§2.2). A block comment hides whole lines behind a delimiter that may be far above, and one
that nests or does not surprises someone either way. One-line `/* … */` would keep lines
independent, but its uses are few: a remark goes on a line of its own, and an argument is
labeled by naming it.

## C's footguns are gone

No octal by leading zero, no implicit string concatenation, no `switch` fallthrough, and no
truthiness. Each is a classic C bug with no compensating benefit. Two more rules close
similar holes:

- **Ignored results must be discarded explicitly** (`_ = f()`), so an unhandled error is
  always visible in the source (§7.14).
- **Struct construction is by name only**, so reordering fields can never silently change
  what a constructor means (§7.11).

## One form per job

- **`::` names everything, `T(...)` makes everything.** A reader learns three patterns and
  then reads declarations, construction and control flow uniformly (§3.4, §7.11). `T(…)` on a
  struct, enum variant, tuple or array always constructs, and a spread takes a value apart
  for it (`B(..a)`, `[N]T(..x)`); only a scalar type converts.
- **`or` and `and` are the conditionals of values**, `if` and `match` the conditionals of
  code: a fallback `x or d`, a chain `x and y`, a capture `x or e => …`, a case block
  `x or { … }` (§10.4). `else` belongs to `if`, and to a pattern binding `P = e else d`,
  which leaves when the pattern does not match (§4.5).
- **`..` means "span or splice"**: ranges and slicing, spreading arguments, and rest
  parameters.
- **`{ }` holds code or members**: blocks, and the bodies of `struct`, `enum`, `union`,
  `effect` and handler literals, never a list of names. An effect set is a sum after `needs`
  (`needs Alloc + Out`), so a signature never ends in a brace pair next to its body (§11.1).
- **The binding forms differ in one character.** `x :: e` is `x: T : e` with `T` inferred, as
  `x := e` is `x: T = e`: `:` for immutable, `=` for mutable.
- **A pattern that can fail is matched with a plain `=`**, the one use of `=` that
  introduces names: `v? = x else return` and `if v? = x`. With `:=` it looked like a declaration of variables, though
  a pattern's names are immutable, and like something that takes a type after the `:`,
  though it does not. By the rule above it would be `v? : x else return`, which reads
  badly. A pattern that can fail is never a place, so no assignment is written the same way
  (§4.5).

## Rejected alternatives

**Significant newlines.** An earlier Gamma ended statements at line breaks. That made the
meaning of a line depend on the one before it, with exceptions for lines that obviously
continue. `;` and `,` say it instead.

**A case-sensitive grammar**, in which `.lower` is a member and `.Upper` a variant, so that
`x and .name` could call a method on the success. It would make naming conventions part of
the grammar. `x and v => v.name` names the value instead.

**Separating effects with `,` like constraints, or constraints with `+` like effects.** They
are different things. An effect set is one value: a union that can be named
(`Io :: Fs + Alloc`) and passed as one argument (`Sched(Out + Clock)`), where a comma would
start the next argument. A `where` clause is a list of separate predicates on different
types, like a parameter list, and there is nothing in it to name or pass (§12.3, §16.3).
