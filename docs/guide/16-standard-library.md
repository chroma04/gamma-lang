# 16. The standard library

[Contents](README.md) · [Previous: Packages](15-packages.md)

The earlier chapters used the library as they went. This one is a tour of all of it: what lives where, what each part is for, and a short, complete example of each. The exact functions of every module are in the [library reference](../std.md); the rule for what may be in the library at all is [§22 of the specification](../../gamma-spec.md#22-the-standard-library-scope-and-admission).

Almost every example here is a whole program. Save one as `tour.gm` and run it with `gamma run tour.gm`, or interpret it with `gamma run --backend=interp tour.gm`: the output is the same.

## Two tiers

- The **core library** is in every module without an import: the ambient effects (`Out`, `Alloc`, `Fs`, ...), allocation (`new`, `make`, `free`, ...), the iterators of [chapter 8](08-iteration.md), `List`, `print`, `assert` and `expect`, the `Duration` and `Instant` types, and the builtin methods of numbers, slices and strings. The language definition needs these.
- The **standard modules** are imported by path: `str :: import "std/str"`. Each has one subject and costs nothing in programs that do not import it. They are written in Gamma, so a program that imports `std/str` or `std/json` gets the same behavior in the interpreter and in compiled code.

The standard library aims to let you build a first real program in each of ten domains without any package: text, data formats, numbers, collections, the system, command-line tools, network and web, concurrency, images, and testing. Each domain has a few *starter programs* (a CSV-to-JSON converter, a JSON API server, a fractal rendered to an image, ...) that fix how deep it goes; the [`examples/`](../../examples/README.md) directory holds a reference implementation of every one. What lies beyond a domain's depth (TLS and other cryptography, databases, user interfaces, other formats and protocols, frameworks) belongs in [packages](15-packages.md); §22.2 lists the domains and §22.6 what the library leaves out, and why.

Four conventions hold across the library, so that learning one module teaches the rest:

1. **No hidden allocation.** A function that allocates says so with `needs Alloc` or takes an allocator. Functions that produce text or bytes write into a buffer you supply, or append to a `List(u8)`.
2. **Failure is a value.** Parsers take a `string` and return `E!T` with an error that says where the problem is; a trap means a documented precondition was broken.
3. **Containers capture the allocator** when they are created, like `List` does, and never perform `Alloc` afterwards.
4. **Sequences are iterators**, not allocated arrays, unless you ask for a list.

## Formatted output

`print` writes to `Out` and `eprint` to `Err`. The template is a compile-time string with `{}` placeholders; each placeholder takes one value, passed as a rest argument (`print("{} of {}\n", n, total)`), and a template without placeholders takes none (`print("hi\n")`). A tuple given as one value prints as a tuple: `print("{}\n", (n, total))` writes `(3, 10)`. Any value prints, structs and enums included:

```gamma
Point :: struct { x, y: f64 }

main :: fn() needs Out {
    print("{} scored {}\n", "Ada", 1200);
    print("{}\n", Point(x: 1.5, y: -2));
    print("{} {} {}\n", [_]u8(1, 2, 3), Maybe.Some(4), "text");
    print("{:<8}|{:>6}|{:^7}|\n", "left", 42, "mid");
    print("{:08.3} {:+} {:#06x} {:b} {:.2e}\n", -3.14159, 5, 255, 5, 1234.5);
    print("{{braces}} and a tab:\t.\n")
}

Maybe :: enum { None, Some(u32) }
```

```
Ada scored 1200
Point(x: 1.5, y: -2)
[1, 2, 3] .Some(4) text
left    |    42|  mid  |
-003.142 +5 0x00ff 101 1.23e3
{braces} and a tab:	.
```

A spec after the colon sets alignment (`<`, `>`, `^`) with an optional fill character, a width, `+`, a base (`x`, `X`, `o`, `b`, with `#` for the prefix), `0` padding, a float precision (`.2`) or scientific notation (`e`). A spec that does not fit its argument is a compile error. The full list is §21.6.1.

### `@write`: formatting into your own sink

Standard output is buffered, and there is no flush to call: what was printed is handed to the system before the program waits on anything (reading input, a socket, a child process, a lock or a channel, sleeping) and when it exits. A program that answers requests over its standard streams, such as a language server, gets each answer out before it waits for the next request. Standard error is not buffered.

`print` is `@write` aimed at `Out`. `@write(sink, template, ..args)` takes the same template and arguments, but calls a function you give it with the pieces of output. It allocates nothing, which makes it the base of every formatting function:

```gamma
main :: fn() needs Out {
    total: usize = 0;
    @write(fn(b) { total += b.len }, "{} items at {:.2}\n", 3, 9.5);
    print("that text is {} bytes\n", total);

    // Pieces go to the sink as they are produced.
    @write(fn(b) { print("[{}]", b) }, "{}-{}", 12, "x");
    print("\n")
}
```

```
that text is 16 bytes
[12][-][x]
```

A function that forwards to `print` or `@write` takes the values as a rest parameter (`args: ..A`, [chapter 6](06-functions.md#rest-parameters)) and passes them on with a spread. Its template is a compile-time parameter, so a mistake in it is reported at the call that wrote it:

```gamma
shout :: fn(A: type, const template: string, args: ..A) needs Out {
    print("!! ");
    print(template, ..args);
    print("\n")
}

main :: fn() needs Out {
    shout("disk {} is {}% full", "sda", 91)
}
```

To keep text rather than print it, append to a list, or format into a new allocation:

```gamma
str :: import "std/str"

main :: fn() needs Out + Alloc {
    line := list(u8);
    defer line.deinit();
    line.write("{:>5}|{:<5}|", 42, "ab");
    line.write("{}", true);
    print("{}\n", line.items);

    s := str.format("{} + {} = {}", 2, 3, 5);
    defer free(s);
    print("{}\n", s)
}
```

`std/io` has `Out` handlers for the same job when the printing is done by code you do not control: `io.ListOut` collects what a block prints into a list, and `io.Capture` into a buffer.

### `std/fmt`

The templates leave out a few presentations that programs ask for: other bases, digit grouping, `%g`-style general form, and text you want as a value. `std/fmt` writes these into a buffer you supply and returns the used part:

```gamma
fmt :: import "std/fmt"

main :: fn() needs Out {
    buf: [fmt.INT_BUF]u8 = ---;
    print("{}\n", fmt.grouped(u32(1234567), ',', buf[..]));
    print("{}\n", fmt.radix(u32(255), 36, buf[..]));
    print("{}\n", fmt.pad_left("7", 4, '0', buf[..]));
    fb: [400]u8 = ---;
    print("{}\n", fmt.fixed(2.675, 2, fb[..]));
    print("{}\n", fmt.general(0.000012345, 4, fb[..]))
}
```

```
1,234,567
73
0007
2.67
1.234e-05
```

(`2.675` is below 2.675 in binary, so rounding to two places gives 2.67.)

## Methods on numbers, slices and strings

Numbers, arrays, slices, strings and pointers have methods built into the language (§21.3). They are listed there; these are the ones used all the time.

```gamma
main :: fn() needs Out {
    // Integers: conversions say what they do on overflow.
    big: i32 = 300;
    print("{} {} {}\n", big.wrap(u8), big.checked(u8), big.sat(u8));
    print("{} {} {}\n", big.min(7), big.clamp(0, 255), (-5).abs());
    print("{}\n", big.to(f64) / 7);

    // Floats.
    print("{} {} {}\n", 2.7.round(i32), 2.7.floor(i32), 9.0.sqrt());

    // Slices and arrays.
    xs := [_]i32(5, -3, 9, 0, 7);
    xs[..].sort();
    print("{}\n", xs);
    print("{} {} {}\n", xs.first(), xs.last(), xs.get(10));
    print("{} {}\n", xs[..].min(), xs[..].max());
    print("{}\n", xs[..].binary_search(7));
    print("{}\n", xs[..].index_of(9));

    words := [_]string("pear", "fig", "banana");
    words[..].sort_by(fn(a, b: ^const string) -> bool => a^.len < b^.len);
    print("{}\n", words);

    buf: [6]u8 = ---;
    buf[..].fill('.');
    buf[0..3].copy_from("abc");
    print("{}\n", buf[..]);

    // Strings are byte slices, so these work on them too.
    path := "src/main.gm";
    print("{} {} {}\n", path.starts_with("src/"), path.ends_with(".gm"), path.index_of('/'));
    print("{} {}\n", path.utf8_valid(), path < "tests")
}
```

`to(T)` traps when the value does not fit, `checked(T)` gives `null`, `wrap(T)` drops the high bits, `sat(T)` clamps. The comparison operators order strings and slices by element, and `is` compares them by value.

## Memory: `List`, hash maps, arenas

`List(T)` is in the core library and `HashMap(K, V)` in `std/collections/hash_map` ([chapter 9](09-memory.md) covers both). The pieces used most:

```gamma
hm :: import "std/collections/hash_map"

main :: fn() needs Out + Alloc {
    names := list(string);
    defer names.deinit();
    names.push("ada");
    names.extend([_]string("grace", "alan"));
    names.sort();
    print("{} {}\n", names.len, names.items);

    last := names.pop();
    print("{} {}\n", last, names.remove(0));

    // Word counts: `entry` stores 0 for a new key and points at the value.
    counts := hm.hash_map(string, u32);
    defer counts.deinit();
    for w in [_]string("a", "b", "a", "c", "a", "b") {
        e := counts.entry(w, 0);
        e.value^ += 1
    }
    print("a={} b={} z={}\n", counts.get("a"), counts.get("b"), counts.get("z"));

    // Maps are unordered; sort the keys when the order matters.
    keys := collect(fn() => counts.keys());
    defer keys.deinit();
    keys.sort();
    print("{}\n", keys.items)
}
```

Allocators are values. `std/arena` hands out memory from chunks and gives everything back at once, which suits a structure built in one phase and dropped in another; `std/fixed_buffer` allocates from a buffer you own, so a program can run with no heap at all:

```gamma
arena :: import "std/arena"
fixed_buffer :: import "std/fixed_buffer"

main :: fn() needs Out + Alloc {
    a := arena.new();                      // chunks come from the current allocator
    defer a.deinit();                      // releases every chunk at once
    with a.allocator() {
        words := list(u32);                // no deinit needed: the arena owns the memory
        for i in 0..1000 { words.push(i) }
        print("{}\n", words.len)
    }

    store: [256]u8 = ---;
    fb := fixed_buffer.over(store[..]);
    with fb.allocator() {
        small := list(u8);
        for i in 0..100 { small.push(i.to(u8)) }
        print("{} of {} bytes used\n", fb.bytes_used() > 100, store.len);
        print("a 1000-byte block runs out: {}\n", out_of_memory(fn() { _ = make(u8, 1000) }))
    }
}
```

```
1000
true of 256 bytes used
a 1000-byte block runs out: true
```

## Iterators

The iterators of the core library are `range`, `each`, `enumerate`, `reversed`, `zip`, `bytes` and `runes`; the functions `collect`, `count` and `nth` run an iterator you hand them. Library modules produce sequences the same way, so these compose:

```gamma
str :: import "std/str"

main :: fn() needs Out + Alloc {
    for i, name in enumerate([_]string("ada", "grace")) { print("{}:{} ", i, name) }
    print("\n");

    for a, b in zip([_]u32(1, 2, 3), [_]string("one", "two")) { print("{}={} ", a, b) }
    print("\n");

    text := "alpha beta  gamma\ndelta";
    fields := collect(str.fields(text));        // an iterator is passed as a call
    defer fields.deinit();
    print("{} fields, the third is {}\n", fields.len, fields[2]);
    print("{} lines, second {}\n", count(str.lines(text)), nth(str.lines(text), 1));

    // Early exit: the iterator stops and runs its cleanup.
    for w in str.split("a,b,c,d", ",") {
        if w is "c" { break }
        print("{} ", w)
    }
    print("\n")
}
```

## Text: `std/str`, `std/ascii`, `std/text`

`std/str` has the byte-oriented string functions. Results are slices of their arguments, so nothing is copied unless the name says so (`join`, `replace_alloc`, `format`):

```gamma
str :: import "std/str"

main :: fn() needs Out + Alloc {
    s := "  key = value  ";
    print("[{}]\n", str.trim(s));
    if kv? = str.split_once(str.trim(s), "=") {
        print("[{}] [{}]\n", str.trim(kv.before), str.trim(kv.after))
    }
    print("{} {} {}\n", str.find("hello", "ll"), str.contains("hello", "z"), str.count("banana", "an"));
    print("{} {}\n", str.strip_prefix("--verbose", "--"), str.strip_suffix("a.txt", ".md"));
    print("{}\n", str.eq_ignore_case("Gamma", "gAMMA"));

    buf: [16]u8 = ---;
    print("{}\n", str.to_upper("shout", buf[..]));

    out := list(u8);
    defer out.deinit();
    str.replace(&out, "a-b-c", "-", "+");
    print("{}\n", out.items);

    joined := str.join([_]string("x", "y", "z"), ", ");
    defer free(joined);
    print("{}\n", joined)
}
```

Parsing numbers is exact. `parse_int` takes any integer type; `parse_float` rounds correctly for any number of digits. The error says where the text went wrong:

```gamma
str :: import "std/str"

main :: fn() needs Out {
    print("{}\n", str.parse_int(u8, "200"));
    print("{}\n", str.parse_int(u8, "256"));
    print("{}\n", str.parse_int(i32, "-0x1F"));
    print("{}\n", str.parse_int(i32, "12a"));
    print("{}\n", str.parse_float(f64, "6.02e23"));
    print("{}\n", str.parse_float(f64, "1.5x"));
    port := str.parse_int(u16, "oops") or 8080;        // a default on any error
    print("{}\n", port);

    // A Builder formats into a buffer you own.
    buf: [32]u8 = ---;
    b := str.builder(buf[..]);
    b.write("{}/{}", 3, 4);
    b.push_byte('!');
    print("{}\n", b.str())
}
```

```
200
!.Overflow
-31
!.InvalidDigit(at: 2)
6.02e23
!.InvalidDigit(at: 3)
8080
3/4!
```

`std/ascii` classifies and converts single bytes (`ascii.is_digit(c)`, `ascii.to_upper(c)`). Real text is Unicode, and `std/text` reads it that way:

```gamma
text :: import "std/text"

main :: fn() needs Out {
    s := "e\u{301}🇫🇷👨\u{200d}👩\u{200d}👧!";
    n: usize = 0;
    for g in text.graphemes(s) { n += 1 }
    print("{} bytes, {} scalar values, {} characters as a reader sees them\n", s.len, count(runes(s)), n);
    if r? = text.decode_rune("€5") { print("U+{:X} takes {} bytes\n", r.rune, r.len) }
    buf: [4]u8 = ---;
    print("{}\n", text.encode_rune(0x1F600, buf[..]))
}
```

`graphemes` implements Unicode's extended grapheme clusters (UAX #29): a letter with its accents, a flag, an emoji family are each one cluster. Use it for anything the user counts or cuts as "characters". `runes(s)` and `s.utf8_valid()` are core.

For Windows APIs, JavaScript and JSON `\u` escapes, `std/text` also speaks UTF-16: `text.encode_utf16(s, buf)` and `text.append_utf16(&units, s)` encode (size the buffer with `text.utf16_len(s)`), and `for r in text.decode_utf16(units)` yields the scalar values back, an unpaired surrogate as U+FFFD; `text.append_rune` turns them into UTF-8.

### Regular expressions: `std/regex`

`std/regex` compiles patterns in the syntax of RE2 and Go: classes, anchors, groups (also named), alternation, greedy and lazy repetition, and the flags `i`, `m` and `s`. Matching takes time linear in the text, whatever the pattern, because the syntax leaves out what would need backtracking (backreferences and lookaround). A compiled `Regex` holds all the memory matching needs, so `find`, `captures`, `matches` and `replace_all` never allocate, apart from the output list you pass:

```gamma
regex :: import "std/regex"

main :: fn() -> regex.Error!() needs Alloc + Out {
    re := try regex.compile("(?P<user>[a-z]+)@(?P<host>[a-z]+\\.org)");
    defer re.deinit();
    text := "write to ada@lovelace.org or alan@turing.org";
    for m in re.matches(text) { print("{} at {}\n", m.text(text), m.start) }

    groups: [3]?regex.Match = [3]?regex.Match(..null);
    if re.captures(text, groups[..]) { print("user {}\n", groups[1]?.text(text)) }

    out := list(u8);
    defer out.deinit();
    re.replace_all(text, "${user} (at ${host})", &out);
    print("{}\n", out.items);

    if !e = regex.compile("[0-9") { print("{}\n", e) }
}
```

```output
ada@lovelace.org at 9
alan@turing.org at 29
user ada
write to ada (at lovelace.org) or alan (at turing.org)
.Syntax(at: 0, what: "missing ']'")
```

Offsets are byte offsets into the text, and `m.text(text)` slices it. The example [`search.gm`](../../examples/search.gm) is a small grep that highlights its matches.

## Files, paths and standard input

File access goes through the `Fs` effect, so a test can swap in an in-memory file system. The helpers in `std/fs` cover whole files and directory walks; the raw operations belong to the `Fs` effect and are called through it (`Fs.open(path, opts)`, `Fs.stat(path)`, `Fs.lstat(path)`, `Fs.canonical(path, buf)`, `Fs.read_link(path, buf)`, `Fs.symlink(target, path)`, `Fs.set_mode(path, mode)`, `Fs.set_modified(path, ns)`, ...), and the files they return are `fs.File` values with the methods `f.read(buf)`, `f.write(bytes)` and `f.seek(offset, from)`. The file types (`File`, `Dir`, `OpenOptions`, `FileInfo`, ...) come from `std/fs`:

```gamma
fs :: import "std/fs"
io :: import "std/io"
path :: import "std/path"

main :: fn() -> IoError!() needs Out + Fs + Rand + Alloc {
    dir := "/tmp/gamma-tour-16";
    try fs.make_dir_all(dir);
    file := "/tmp/gamma-tour-16/notes.txt";

    try fs.write_all(file, "first\nsecond\n");
    try fs.append(file, "third\n");
    data := try fs.read_all(file);
    defer free(data);
    print("{} bytes, {} lines\n", data.len, count(lines_of(data)));

    info := try Fs.stat(file);
    print("size {} kind {}\n", info.size, info.kind);

    // write_atomic: readers see the old file or the new one, never half of it.
    try fs.write_atomic(file, "replaced\n");

    for r in fs.entries(dir) {
        e := try r;
        print("entry {} ({})\n", e.name, path.extension(e.name))
    }

    if !e = fs.read_all("/tmp/gamma-tour-16/missing") { print("error: {}\n", e) }

    try Fs.remove(file);
    try Fs.remove_dir(dir)
}

lines_of :: fn(data: []const u8) needs Yield(string) {
    start: usize = 0;
    for i in 0..data.len {
        if data[i] is '\n' {
            yield(data[start..i]);
            start = i + 1
        }
    }
}
```

`std/path` works on path strings without touching the file system: `base_name`, `dir_name`, `extension`, `stem`, `clean`, `join`, `relative_to`:

```gamma
path :: import "std/path"

main :: fn() needs Out + Alloc {
    p := "/usr/lib/libc.so.6";
    print("{} {} {} {}\n", path.base_name(p), path.dir_name(p), path.extension(p), path.stem(p));
    buf: [64]u8 = ---;
    print("{}\n", path.clean("a//b/./c/../d", buf[..]));
    joined := path.join_alloc([_]string("data", "2026", "report.txt"));
    defer free(joined);
    print("{} {}\n", joined, path.relative_to("/srv/www/css", "/srv/www"))
}
```

Standard input is the `In` effect. `io.reader()` reads it a line at a time; `io.read_all()` takes it whole. Handlers redirect the same code to a string or a file, so a function written against `In` and `Out` is testable:

```gamma
io :: import "std/io"

shout_lines :: fn() -> IoError!() needs In + Out {
    r := io.reader();
    while line? = try r.next_line() {
        print("{}!\n", line)
    }
}

main :: fn() needs Out {
    input := io.StringIn(data: "one\ntwo\nthree");
    with &input {
        shout_lines() or e => print("failed: {}\n", io.describe(e))
    }
}
```

`io.describe(e)` turns an `IoError` into a short message for `error: ...` lines.

`fs.make_dir_all(path)` creates a directory and its parents, and `fs.remove_all(path)` removes a tree, never following a symbolic link out of it. For scratch space, `fs.temp_dir()` is the system's directory for temporary files, and `fs.create_temp(dir, prefix, buf)` and `fs.make_temp_dir(dir, prefix, buf)` create a file or directory under a fresh random name, never one that already exists, writing its path into `buf` (`dir.len + prefix.len + fs.TEMP_EXTRA` bytes are enough).

### Glob patterns: `std/glob`

`std/glob` matches paths against shell wildcards: `*` and `?` within a component, sets such as `[a-z]`, alternatives `{gm,md}`, and `**` for any number of directories. `matches` compares a pattern with a path, and `glob` finds the files that match, reading only the directories the pattern can reach and yielding them in a fixed, sorted order:

```gamma
fs :: import "std/fs"
glob :: import "std/glob"
path :: import "std/path"

main :: fn() -> IoError!() needs Fs + Alloc + Rand + Env + Out {
    print("{} {}\n", glob.matches("src/**/*.gm", "src/net/http.gm"), glob.matches("*.{png,jpg}", "photo.gif"));
    print("{} {}\n", glob.matches("*", ".bashrc"), glob.matches(".*", ".bashrc"));  // as in shells

    // A small tree in a temporary directory, then the files that match.
    buf: [512]u8 = ---;
    root := try fs.make_temp_dir(fs.temp_dir(), "guide-", buf[..]);
    defer fs.remove_all(root) or {};
    for name in [_]string("src/main.gm", "src/net/http.gm", "src/net/notes.md", "README.md") {
        file := path.join_alloc([_]string(root, name));
        defer free(file);
        try fs.make_dir_all(path.dir_name(file));
        try fs.write_all(file, name)
    }
    pattern := path.join_alloc([_]string(root, "**/*.{gm,md}"));
    defer free(pattern);
    total: u64 = 0;
    for r in glob.glob(pattern) {
        e := try r;
        size := (try Fs.stat(e.path)).size;
        total += size;
        print("{:>3}  {}\n", size, path.relative_to(e.path, root) or e.path)
    }
    print("{:>3}  in all\n", total)
}
```

```output
true false
false true
  9  README.md
 11  src/main.gm
 15  src/net/http.gm
 16  src/net/notes.md
 51  in all
```

As in shells, wildcards do not match names that start with a dot unless the pattern has the dot, or `hidden: true` is passed. The example [`sizes.gm`](../../examples/sizes.gm) totals the sizes of the files its patterns match.

### Running programs: `std/process`

Child processes are the `Proc` effect, like files are `Fs`. `process.output` runs a command to completion (no shell: the first element is the program, found in `PATH` unless it has a path separator) and collects what it writes; `process.status` only waits for it. Options choose what the child's standard streams are connected to (`Inherit`, `Null` or `Pipe`), its working directory and its environment:

```gamma
process :: import "std/process"

main :: fn() -> IoError!() needs Out + Proc + Alloc {
    out := try process.output([_]string("sh", "-c", "echo hello; echo oops >&2; exit 3"));
    defer out.deinit();
    print("{} {} [{}] [{}]\n", out.status, process.success(out.status),
          string(out.out.items), string(out.err.items));

    // The same program, in another directory and with its own environment.
    env := [_]string("GREETING=hi");
    opts := process.SpawnOptions(dir: "/", env: env[..]);
    out2 := try process.output([_]string("sh", "-c", "echo $GREETING from $(pwd)"), opts);
    defer out2.deinit();
    print("{}", string(out2.out.items))
}
```

A program that may hang is run with `process.output_within(argv, limit, opts, input)`: it kills the program (with everything it started, when `opts.group` is set) after `limit`, reports `timed_out` in the result, and can feed `input` to the program's standard input on a thread of its own. `process.watch(child, limit)` puts the same limit on a child you drive yourself, and `disarm` ends it. Both need `Sys` for the threads.

For more control use the operations themselves: `Proc.spawn` gives a `Child`; with `stdin: .Pipe` the child's input is fed with `Proc.write` (`child.write(bytes)`) and ended with `Proc.close_in`; `Proc.read` (`child.read(buf)`) waits until one of the piped output streams has data and tells which one it came from (so two streams cannot block each other); `wait` gives the `ExitStatus` (`Exited(code)`, or on POSIX systems `Signaled(signal)`) and must be called for every child; `try_wait` is `wait` that does not block: it gives `null` while the child runs and the status once it has ended (which also releases the child); `kill` ends it forcibly. `SpawnOptions.program` names the file to run when `argv[0]` should only be the name the child sees. A program that reads all its input before writing can deadlock with a caller that writes everything before reading; interleave `write` and `read`, or close the input first. In tests, `Proc.spawn` is refused with `PermissionDenied`.

## Time and randomness

Durations and instants are core, and `std/time` builds them (`time.ms(10)`); `Clock` is the effect that supplies them (a test handler gives a fake clock, so `sleep` costs nothing). `std/time` adds the calendar, in UTC, with RFC 3339 text:

```gamma
time :: import "std/time"

main :: fn() -> time.ParseError!() needs Out + Clock {
    started := Clock.now();
    Clock.sleep(time.ms(5));
    took := Clock.now().since(started);
    print("slept at least 5 ms: {}\n", took.to_ms() >= 5);

    t := time.from_unix(1_700_000_000 * 1_000_000_000);
    buf: [time.RFC3339_LEN]u8 = ---;
    print("{} {}\n", time.format_rfc3339(t, buf[..]), time.weekday(t.date));

    d := try time.parse_date("2024-01-31");
    db: [10]u8 = ---;
    print("{}\n", time.format_date(time.add_months(d, 1), db[..]));  // clamps to the month's end
    dur: [time.DURATION_LEN]u8 = ---;
    print("{}\n", time.format_duration(time.secs(3725).plus(time.ms(500)), dur[..]));
    r := try time.parse_rfc3339("2024-05-17T11:30:00+02:00");         // converted to UTC
    print("{}\n", time.format_rfc3339(r, buf[..]))
}
```

`std/time/zone` converts between UTC and local civil time. A `Zone` is read from TZif data (the files of the IANA time zone database, or any RFC 8536 file) or built from a POSIX `TZ` rule, and owns its tables from the allocator that was current when it was made. A local time can be ambiguous or not exist when the clocks change, so `from_local` says which instead of guessing:

```gamma
time :: import "std/time"
zone :: import "std/time/zone"

main :: fn() -> zone.ZoneError!() needs Out + Alloc + Fs + Env {
    paris := try zone.load("Europe/Paris");             // $TZDIR/Europe/Paris, or /usr/share/zoneinfo
    defer zone.deinit(&paris);
    t := time.parse_rfc3339("2024-10-27T00:30:00Z") or trap("bad time");
    local := zone.to_local(&paris, t);
    buf: [zone.RFC3339_LOCAL_LEN]u8 = ---;
    print("{}\n", zone.format_rfc3339_local(local, buf[..]));     // 2024-10-27T02:30:00+02:00
    match zone.from_local(&paris, local.time) {                  // the clocks went back at 03:00
        .Unique(secs) => print("once: {}\n", secs),
        .Ambiguous(a) => print("twice: {} and {}\n", a.earlier, a.later),
        .Missing(m) => print("never: {} {}\n", m.before, m.after),
    }
}
```

`zone.local()` follows `$TZ` and `/etc/localtime`, and `zone.utc()`, `zone.fixed(seconds)` and `zone.from_tz_string("CET-1CEST,M3.5.0,M10.5.0/3")` need no file. Instants are Unix seconds, so the whole range of dates works.

`time.parse_duration("1h30m")` reads back what `time.format_duration` writes, exactly, for command-line options and configuration. The ISO 8601 week calendar is there too: `time.iso_week(d)` gives the week-numbering year and week, `time.from_iso_week(2004, 53, .Friday)` goes back, `time.day_of_year(d)` and `time.from_ordinal(year, day)` convert ordinal dates, and `format_iso_week`/`parse_iso_week` and `format_ordinal`/`parse_ordinal` handle the text forms `2004-W53-5` and `2004-366`.

Randomness is the `Rand` effect, filled from the operating system by default and from a fixed seed in tests. `std/random` builds the usual draws on it without modulo bias, and has a seedable generator that is itself a `Rand` handler, for reproducible runs:

```gamma
random :: import "std/random"

main :: fn() needs Out {
    r := random.seeded(42);
    with &r {
        print("{} {}\n", random.range(T: u8, 1, 7), random.below(T: u32, 100));
        xs := [_]u32(1, 2, 3, 4, 5, 6);
        random.shuffle(T: u32, xs[..]);
        print("{}\n", xs);
        print("{}\n", random.choice(T: string, [_]string("rock", "paper", "scissors")))
    }
}
```

The same seed gives the same sequence on every run and every platform.

## Logging

`std/log` is logging as an effect: code writes records, and whoever runs it chooses what happens to them. Records below the handler's level cost almost nothing, because nothing is formatted for them:

```gamma
log :: import "std/log"

work :: fn() needs log.Log {
    log.debug("not shown at the default level");
    log.info("starting {}", "up");
    log.warn("{} of {} retries used", 2, 3)
}

main :: fn() needs Out + Err + Alloc {
    plain := log.ErrLog();                      // lines on standard error
    with &plain { work() }

    // Collect the records instead: handy in a test.
    text := list(u8);
    defer text.deinit();
    sink := log.ListLog(list: &text, min: .Debug);
    with &sink { work() }
    print("{}", text.items)
}
```

`log.StampedLog` adds the time from the `Clock` effect to each line; `log.ErrLog` needs only `Err`.

## Threads and fibers

`std/thread` starts operating-system threads. A thread runs a function pointer with one argument; shared data is protected by a `Mutex`, announced with a `Condvar`, counted with a `WaitGroup`, or passed through a bounded `Channel`:

```gamma
thread :: import "std/thread"

Job :: struct {
    results: thread.Channel(u64),
    pending: thread.WaitGroup,
    base: u64,
}

worker :: fn(j: ^Job) needs Sys {
    sum: u64 = 0;
    for i in 0..1000 { sum += i * j.base }
    _ = j.results.send(sum);
    j.pending.done()
}

main :: fn() -> IoError!() needs Out + Sys + Alloc {
    j := Job(results: thread.channel(u64, 8), pending: thread.wait_group(), base: 1);
    defer j.results.deinit();

    j.pending.add(3);
    for _ in 0..3 {
        t := try thread.spawn(worker, &j);
        t.detach()                          // never joined; `pending` says when it is done
    }
    j.pending.wait();                       // all three have sent
    j.results.close();

    total: u64 = 0;
    while v? = j.results.recv() { total += v }
    print("total {}\n", total);

    // A mutex-protected counter, with joined threads.
    c := Counter(n: 0, m: thread.mutex());
    ts := [4]?thread.Thread(..null);
    for i in 0..4 { ts[i] = try thread.spawn(count_up, &c) }
    for i in 0..4 { ts[i]?.join() }
    print("counter {}\n", c.n)
}

Counter :: struct {
    n: u64,
    m: thread.Mutex,
}

count_up :: fn(c: ^Counter) needs Sys {
    for _ in 0..1000 {
        c.m.lock();
        c.n += 1;
        c.m.unlock()
    }
}
```

```
total 1498500
counter 4000
```

A thread starts with no handlers installed; `thread.defaults(body)` installs the usual ones for a thread that prints or allocates. `t.detach()` lets a thread run on its own: its resources are released when it ends. When `main` returns the process exits, and a detached thread still running is stopped where it is, without running its `defer`s, so wait for the ones whose work you need.

The interpreter runs threads in turns, always switching at the same points, so a program that works only under one schedule can pass every run there. `gamma run --backend=interp --seed=N` (also for `test` and `bench`) lets the number `N` choose instead: how long each turn is and which thread runs next, a futex wake-up that comes early (the `std/thread` primitives wait again, as they must on any system), and reads and writes of files, sockets, pipes and standard input that move fewer bytes than asked, as a system may. A correct program prints the same for every seed; one that does not is racing, or assumes a read returns everything at once. The same seed gives the same run again, so a failure can be reproduced; try a range of seeds in a loop.

`std/fiber` is a cooperative scheduler for [fibers](12-fibers.md): tasks that take turns on one thread by calling `fiber.Sched.yield_now()`. It is the scheduler sketched in chapter 12, ready to use. Tasks pass values through `std/fiber/channel`, a bounded channel like `thread.Channel` but without locks: a task that sends to a full channel or receives from an empty one is parked, and runs again once another task changes the channel.

```gamma
fiber :: import "std/fiber"
chan :: import "std/fiber/channel"

produce :: fn(c: ^chan.Channel(u32)) needs fiber.Sched(Out) {
    defer c.close();                   // receivers then drain the channel and get null
    for i in 1..6 { _ = c.send(i * i) }
}

consume :: fn(c: ^chan.Channel(u32)) needs fiber.Sched(Out) + Out {
    while x? = c.recv() { print("{} ", x) }
    print("\n")
}
```

Both tasks run under `fiber.scheduler(Out)`, so both name its `Sched(Out)`; only `consume` prints. The channel operations take the scheduler's effects from the task that calls them, and `close` performs none, so a `defer` can close the channel. [`fibers.gm`](../../examples/fibers.gm) is a complete pipeline.

`std/fiber/generator` runs an iterator on a fiber, so that you can pull its values one at a time with `next()` and advance two iterators alternately ([chapter 12](12-fibers.md#pull-style-generators)).

## Collections

`List` is core. The other containers are modules of their own, because their functions are methods and a module has one namespace. The hash map is `std/collections/hash_map` (`hm.hash_map(K, V)`, [chapter 9](09-memory.md)); five more follow:

```gamma
dq :: import "std/collections/deque"
hp :: import "std/collections/heap"
bs :: import "std/collections/bitset"
om :: import "std/collections/ordered_map"

Job :: struct {
    name: string,
    cost: u32,
}

main :: fn() needs Out + Alloc {
    // A double-ended queue: constant time at both ends.
    d := dq.deque(u32);
    defer d.deinit();
    d.push_back(2);
    d.push_back(3);
    d.push_front(1);
    print("{} {} {}\n", d.pop_front(), d.pop_back(), d.len());

    // A priority queue: the cheapest job first.
    h := hp.heap_by(fn(a, b: ^const Job) -> bool => a.cost < b.cost);
    defer h.deinit();
    h.push(Job(name: "compile", cost: 30));
    h.push(Job(name: "lint", cost: 5));
    h.push(Job(name: "test", cost: 20));
    while j? = h.pop() { print("{} ", j.name) }
    print("\n");

    // A set of small integers, one bit each.
    seen := bs.bitset(100);
    defer seen.deinit();
    seen.insert(42);
    seen.insert(7);
    print("{} {} {}\n", seen.contains(42), seen.contains(8), seen.count());
    for i in seen.items() { print("{} ", i) }
    print("\n");

    // A map that keeps its keys in order, with range queries.
    m := om.ordered_map(u32, string);
    defer m.deinit();
    m.put(30, "thirty");
    m.put(10, "ten");
    m.put(20, "twenty");
    m.put(40, "forty");
    print("{} {}\n", m.first(), m.last());
    for e in m.range(15, 40) { print("{}={} ", e.key, e.value) }   // 15 <= key < 40
    print("\n");
    for e in m.entries() { print("{} ", e.key) }
    print("\n")
}
```

`ordered_map` orders by `<`, or by a function you give it (`om.ordered_map_by(K, V, less)`, as `heap_by` does). Lookups, insertions and removals take O(log n) comparisons.

`std/collections/soa_list` is a `List` stored by field ([chapter 4](04-types.md#structure-of-arrays)): `push`, `pop`, `insert`, `remove`, `extend` and the rest work on whole elements, and `items` is a `#soa []S`, so a loop that reads one field reads one contiguous column:

```gamma
sl :: import "std/collections/soa_list"

Body :: struct {
    mass: f64,
    x, v: f64,
}

main :: fn() needs Out + Alloc {
    bodies := sl.soa_list(Body);
    defer bodies.deinit();
    for i in 0..4 { bodies.push(Body(mass: i.to(f64) + 1, x: 0, v: i.to(f64))) }
    for i in 0..bodies.len() { bodies.items[i].x += bodies.items[i].v * 0.5 }
    total: f64 = 0;
    for m in bodies.items.mass { total += m }      // one column: []f64
    print("{} {} {}\n", total, bodies.items.x, bodies.pop())
}
```

## Bytes and encodings

`std/bytes` reads and writes integers in a chosen byte order and takes a record apart with a cursor. `std/encoding/hex` and `std/encoding/base64` are RFC 4648. All of them write into a buffer you supply or append to a list:

```gamma
bytes :: import "std/bytes"
hex :: import "std/encoding/hex"
base64 :: import "std/encoding/base64"

main :: fn() needs Out + Alloc {
    packet := list(u8);
    defer packet.deinit();
    bytes.append_int(T: u16, &packet, 0xCAFE, .Big);
    bytes.append_int(T: u32, &packet, 7, .Little);
    packet.extend("hi");

    hexbuf: [32]u8 = ---;
    print("{}\n", hex.encode(packet.items, hexbuf[..], false));    // cafe070000006869

    r := bytes.Reader(data: packet.items);
    magic := r.int(u16, .Big) or return;
    len := r.int(u32, .Little) or return;
    body := r.take(2) or return;
    print("{:x} {} {}\n", magic, len, body);
    print("{}\n", r.take(5));                                      // too few bytes left: null

    b64: [32]u8 = ---;
    text := base64.encode("foobar", b64[..], base64.Options());
    print("{}\n", text);
    raw: [24]u8 = ---;
    print("{}\n", base64.decode(text, raw[..], base64.Options()));
    print("{}\n", base64.decode("Zm9v!", raw[..], base64.Options()));

    short: [4]u8 = ---;
    print("{}\n", hex.decode("4g", short[..]))
}
```

### Checksums and digests: `std/hash`

`std/hash` has the fixed, unkeyed functions programs use to check data: CRC-32 (the checksum of gzip and PNG), Adler-32 (that of zlib) and SHA-256. Each works in one call or as a stream you feed in pieces, with the same result however the data is split. Digests are plain `[32]u8` arrays; `std/encoding/hex` makes them text:

```gamma
hash :: import "std/hash"
hex :: import "std/encoding/hex"

main :: fn() needs Out {
    print("{:08x}\n", hash.crc32.checksum("123456789"));

    d := hash.sha256.sum("abc");
    out: [64]u8 = ---;
    print("{}\n", hex.encode(d[..], out[..], false));

    s := hash.sha256.init();
    for piece in [_]string("a", "", "b", "c") { s.update(piece) }
    print("{}\n", s.final() is d)
}
```

```
cbf43926
ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
true
```

These are for detecting corruption and identifying content. Ciphers, keyed MACs, signatures and password hashing are not in the standard library; use a package that is maintained for it.

### JSON: `std/json`

`std/json` parses RFC 8259 JSON into a tree of `Value`s and writes it back. The parser accepts exactly what the RFC allows (no trailing commas, no comments, no leading zeros) and its errors carry the byte offset. A `Document` owns the memory of its tree and frees it all at once:

```gamma
json :: import "std/json"

main :: fn() -> json.WriteError!() needs Out + Alloc {
    text := "{\"name\": \"gamma\", \"tags\": [1, 2.5, \"x\\u00e9\"], \"n\": 12}";
    doc := json.parse(text) or e => {
        print("bad json: {}\n", e);
        return
    };
    defer doc.deinit();

    if name? = doc.root.get("name") {
        match name {
            .String(s) => print("name = {}\n", s),
            _ => print("name is not a string\n"),
        }
    }
    if v? = doc.root.get("n") {
        match v {
            .Number(n) => print("n = {}\n", n.to_i64()),             // null unless it is an integer
            _ => {}
        }
    }
    tags := doc.root.get("tags") or return;
    if t? = tags.at(1) {
        match t {
            .Number(n) => {
                f := n.to_f64();
                print("{} exact={}\n", f.value, f.exact)
            }
            _ => {}
        }
    }

    // Errors say where.
    bad := "[1, 2,]";
    if !e = json.parse(bad) {
        p := json.position(bad, 6);
        print("{} at line {} column {}\n", e, p.line, p.column)
    }

    // Write the tree back (the last argument is the indent; 0 is compact).
    out := list(u8);
    defer out.deinit();
    try json.write(&out, doc.root, 0);
    print("{}\n", out.items)
}
```

Output can also be produced without building a tree, with a `Writer` that keeps the commas, colons and escaping right:

```gamma
json :: import "std/json"

main :: fn() -> json.WriteError!() needs Out + Alloc {
    out := list(u8);
    defer out.deinit();
    w := json.writer(&out, 2);              // indent by two spaces; 0 for compact
    try w.begin_object();
    try w.key("name");
    try w.write_string("Ada \"the first\"");
    try w.key("scores");
    try w.begin_array();
    for s in [_]i32(90, 85, 100) { try w.write_int(s) }
    try w.end_array();
    try w.key("ratio");
    try w.write_float(0.1 + 0.2);
    try w.end_object();
    print("{}\n", out.items)
}
```

A float is written in the shortest form that reads back as the same value, NaN and infinities are an error, and a number parsed from text keeps its exact literal when written again. See the [reference](../std/json.md) for how duplicate keys, lone surrogates and the nesting limit are treated.

### TOML: `std/toml`

`std/toml` reads TOML 1.0, the format of configuration files such as `gamma.toml`, into a tree of `Value`s, and writes a tree back. `get` takes a key or a dotted key, and `get_int`, `get_string` and their siblings give `null` both for a missing setting and for one of the wrong kind, so a default follows with `or`:

```gamma
toml :: import "std/toml"

CONFIG ::
    \\name = "inventory"
    \\
    \\[server]
    \\port = 9000
    \\hosts = ["alpha", "beta"]
    \\
    \\[[backup]]
    \\path = "/srv/data"
    \\keep = 7

main :: fn() needs Alloc + Out {
    doc := toml.parse(CONFIG) or e => {
        if .Invalid(at, what) = e {
            p := toml.position(CONFIG, at);
            print("line {}, column {}: {}\n", p.line, p.column, what)
        }
        return
    };
    defer doc.deinit();
    cfg := doc.root;

    // Settings with defaults: missing or of the wrong kind gives the default.
    port := cfg.get_int("server.port") or 8080;
    timeout := cfg.get_float("server.timeout") or 2.5;
    print("{} on port {}, timeout {} s\n", cfg.get_string("name") or "?", port, timeout);
    for h in cfg.get_array("server.hosts") or empty_slice(toml.Value) { print("host {}\n", h.as_string() or "?") }
    for b in cfg.get_array("backup") or empty_slice(toml.Value) {
        print("backup {} keeping {}\n", b.get_string("path") or "?", b.get_int("keep") or 1)
    }

    // Write a tree back as TOML.
    out := list(u8);
    defer out.deinit();
    toml.write(&out, cfg.get_table("server") or empty_slice(toml.Entry));
    print("{}", out.items);

    bad := "port = 80\nport = 81\n";
    if !e = toml.parse(bad) { print("{}\n", e) }
}
```

```output
inventory on port 9000, timeout 2.5 s
host alpha
host beta
backup /srv/data keeping 7
port = 9000
hosts = ["alpha", "beta"]
.Invalid(at: 10, what: "duplicate key")
```

The parser rejects whatever TOML 1.0 rejects, such as a key or a table defined twice, and gives the byte offset, which `position` turns into a line and a column. Each `Entry` also keeps the offset of its key, so a program can point at a setting it does not accept: [`tidy.gm`](../../examples/tidy.gm) reads its rules this way, with defaults and `[[override]]` sections.

## CSV and statistics

`std/csv` reads and writes RFC 4180 records. A reader gives one record at a time as a slice of fields that stays valid until the next call; `header()` reads a record whose fields stay valid until `deinit`, for the column names. `std/stats` summarizes `f64` samples in one pass (count, mean, variance, extremes), and gives quantiles of sorted data, histograms, correlation, least-squares lines and confidence intervals:

```gamma
csv :: import "std/csv"
stats :: import "std/stats"
str :: import "std/str"

main :: fn() -> csv.Error!() needs Alloc + Out {
    text := "name,score\nada,91\n\"grace, h\",78\nalan,85\n";
    r := csv.reader(text);
    defer r.deinit();
    header := try r.header();
    col := header.index_of("score")?;
    scores := list(f64);
    defer scores.deinit();
    while row? = try r.next() { scores.push(str.parse_float(f64, row[col])!) }
    s := stats.summarize(scores.items);
    scores.sort();
    print("n={} mean={:.1} sd={:.1} median={}\n", s.count, s.mean()?, s.stddev()?, stats.median(scores.items)?);

    out := list(u8);
    defer out.deinit();
    w := csv.writer(&out, csv.Options(crlf: false));
    w.record([_]string("name", "note")[..]);
    w.field("grace, h");
    w.formatted("{:.1}%", 78.0);
    w.end_record();
    print("{}", out.items)
}
```

```output
n=3 mean=84.7 sd=6.5 median=85
name,note
"grace, h",78.0%
```

### Big integers: `std/big`

`std/big` computes exactly with integers of any size. An `Int` owns its memory, and its operations change it in place, as the compound assignments do: `x.mul(y)` makes `x` the product, and a value that is still needed is copied first with `clone`. Division truncates toward zero and the remainder takes the sign of the dividend, as `/` and `%` do on the built-in integers:

```gamma
big :: import "std/big"

main :: fn() -> big.ParseError!() needs Alloc + Out {
    // 2^200, built in place: the operations change their receiver, as `*=` does.
    x := big.from_i64(2);
    defer x.deinit();
    x.pow(200);
    s := x.to_string();
    defer free(s);
    print("2^200 = {}\n", s);

    // Numbers too large for any integer type, from text, in any base.
    y := try big.parse("ffff_ffff_ffff_ffff_ffff_ffff_ffff_ffff_ffff", 16);
    defer y.deinit();
    q := x.clone();                     // keep x: copy it first
    defer q.deinit();
    r := big.new();
    defer r.deinit();
    q.div_rem(y, &r);                   // q = x / y, r = x % y
    print("quotient {}, remainder has {} bits\n", q.to_i64(), r.bit_len());
    print("x > y: {}, x as f64: {}\n", x.compare(y) > 0, x.to_f64());
    if !e = big.parse("12x4") { print("{}\n", e) }
}
```

```output
2^200 = 1606938044258990275541962092341162602522202993782792835301376
quotient 72057594037927936, remainder has 57 bits
x > y: true, x as f64: 1.6069380442589903e60
.Syntax(2)
```

Shifts and the bitwise operations (`bit_and`, `bit_or`, `bit_xor`, `bit_not`) treat a negative number as two's complement with ones in all its high bits, as `>>`, `&`, `|`, `~` do on signed integers, so `shr` rounds toward negative infinity and `-1` is all ones. Multiplication switches to Karatsuba's method for large numbers, and text of thousands of digits is written and read in halves rather than digit group by digit group. The example [`factorial.gm`](../../examples/factorial.gm) computes factorials such as 1000!, which has 2568 digits.

## URLs, HTTP and the terminal

`std/url` parses RFC 3986 URLs into components that are slices of the text, still percent-encoded, and decodes, encodes and resolves them. `std/http` is an HTTP/1.1 client (`http.get`, `http.request`) and a server that calls a function of yours for each request (`http.serve`, which reads the `Clock` to date each reply); without TLS, since cryptography belongs in packages. `std/term` styles text with ANSI colors through a `Painter`. `term.painter()` (standard output) and `term.error_painter()` (standard error) turn colors on only when their stream is a terminal (`Out.terminal()`, `Err.terminal()`) and the environment's conventions (`NO_COLOR`, `TERM=dumb`) do not switch them off, so output piped to another program or a file stays plain:

```gamma
url :: import "std/url"
http :: import "std/http"
term :: import "std/term"

hello :: fn(req: http.Request, res: ^http.Response) needs Alloc {
    res.body.write("hello, {}\n", req.query or "world")
}

serve :: fn() -> IoError!() needs Alloc + Net + Clock {
    l := try Net.listen("127.0.0.1", 8080);
    http.serve(l, hello)                        // checked, not run here; Clock dates replies
}

main :: fn() needs Alloc + Env + Out {
    u := url.parse("http://example.com:8080/a%20b?lang=en#top")!;
    print("{} {} {} {:q}\n", u.host, u.port, u.path, u.query?);
    for key, value in url.query_pairs("q=gamma+lang&page=2") { print("{}={} ", key, value) }
    buf: [32]u8 = ---;
    print("\n{}\n", url.decode("gamma+lang", buf[..], form: true)!);
    p := term.painter();                        // plain here: the output is captured
    p.print(term.Style(fg: .Green, bold: true), "ok\n")
}
```

```output
"example.com" 8080 /a%20b "lang=en"
q=gamma+lang page=2 
gamma lang
ok
```

The examples [`csv_to_json.gm`](../../examples/csv_to_json.gm), [`colstats.gm`](../../examples/colstats.gm) and [`todo_api.gm`](../../examples/todo_api.gm) (a JSON API server with tests over the in-memory network) put these modules to work.

## Compression: `std/compress`

`std/compress` reads and writes DEFLATE data and its two wrappers: zlib (inside PNG images) and gzip (`.gz` files, HTTP's `Content-Encoding: gzip`). Each format has a pair of functions that append to a `List(u8)`; decompression checks the wrapper's checksum and reports malformed data with its offset. Compression takes zlib's levels, 0 (stored) to 9 (smallest):

```gamma
compress :: import "std/compress"

main :: fn() -> compress.Error!() needs Alloc + Out {
    text := "how much wood would a woodchuck chuck if a woodchuck could chuck wood";
    packed := list(u8);
    defer packed.deinit();
    compress.gzip_compress(text, &packed, 9);
    print("{} -> {} bytes\n", text.len, packed.len);

    back := list(u8);
    defer back.deinit();
    try compress.gzip_decompress(packed.items, &back);
    print("{}\n", back.items is text);

    packed[10] ~= 0xff;                       // damage the first block's header
    if !e = compress.gzip_decompress(packed.items, &back) { print("{}\n", e) }
}
```

```
69 -> 58 bytes
true
.Malformed(10)
```

Everything happens in memory: read a file with `fs.read_all` and decompress the result. Since a small input can expand enormously, give the decompressors a `limit` when the data comes from someone else. The example [`logscan.gm`](../../examples/logscan.gm) summarizes server logs whether or not they are compressed.

## Images: `std/image`

`std/image` is a buffer of RGBA pixels with the drawing a chart or a rendering needs (lines, outlined and filled rectangles and circles, clipped to the image, blended when translucent), conversion to grayscale, scaling, and two file formats: PNG and Netpbm. `read` recognizes either from the first bytes; `write` produces the format a file name's extension asks for, and `write_png`, `write_ppm` and `write_pgm` take options:

```gamma
image :: import "std/image"

main :: fn() -> image.Error!() needs Alloc + Out {
    img := try image.new(8, 5, image.WHITE);
    defer img.deinit();
    img.rect(0, 0, 8, 5, image.BLACK);
    img.line(1, 3, 6, 1, image.rgb(200, 0, 0));
    img.fill_circle(5, 3, 1, image.rgba(0, 0, 255, 128));  // blended over what is there

    png := list(u8);
    defer png.deinit();
    img.write(&png, image.format_of("chart.png")?);    // the bytes of a .png file
    back := try image.read(png.items);
    defer back.deinit();
    print("{} bytes, same pixels: {}\n", png.len, back.pixels is img.pixels);

    small := try img.scale(4, 3);
    defer small.deinit();
    small.grayscale();
    text := list(u8);
    defer text.deinit();
    small.write_pgm(&text, plain: true);
    print("{}", string(text.items))
}
```

```
114 bytes, same pixels: true
P2
4 3
255
51 102 63 12
108 177 116 63
12 63 66 32
```

Like the other formats, files are bytes in memory, read with `fs.read_all` and written with `fs.write_all`. The image has no text: label a chart in the program's output, as [`plot.gm`](../../examples/plot.gm) does. [`fractal.gm`](../../examples/fractal.gm) renders the Mandelbrot set and [`imgconvert.gm`](../../examples/imgconvert.gm) converts and scales image files.

## Testing: `std/testing`

The core library has what one test needs: `expect`, `expect_eq`, `ok` and the handlers a test runs under ([chapter 13](13-safety.md#tests)). `std/testing` runs a test body many times. `property(n, body)` gives it `n` random inputs through `Rand` and reports the smallest one that fails; `fail_each_allocation(body)` makes each of its allocations fail in turn and checks that the rest is released. A `Tracker` counts the allocations of a piece of code, to show that a path does not allocate:

```gamma test
testing :: import "std/testing"

test "a list that has room does not allocate" {
    t := testing.tracker();
    with testing.allocator(&t) {
        xs := list(u32);
        defer xs.deinit();
        xs.reserve(100);
        before := t.allocations;
        for i in 0..100 { xs.push(u32(i)) }
        expect_eq(t.allocations, before)
    }
}
```

## The rest of the tour

| Module | For |
| --- | --- |
| `std/cli` | command-line options as an iterator: short and long flags, values, positional arguments, generated help, subcommands (`Command`, `find_command`, `commands_help`) |
| `std/math` | `sin`, `cos`, `exp`, `log`, `pow`, `sqrt`, ... on `f64`, written in Gamma so every back end gives identical results; also `asinh`/`acosh`/`atanh`, `erf`/`erfc`, `lgamma`/`tgamma`, `frexp`/`ldexp`/`nextafter`, and integer `gcd`, `lcm`, `isqrt`, `ilog2`, `ilog10`, `div_floor` and `mod_floor` for every integer type |
| `std/complex` | the type `Complex(T)` with its arithmetic (`add`, `mul`, `div`, `conj`, `abs`, …), and `exp`, `log`, `sqrt`, `pow`, the trigonometric and hyperbolic functions and their inverses, `arg` and `from_polar` on `Complex(f64)`, with the branch cuts of C99, also in pure Gamma |
| `std/net` | the types `Socket`, `Listener` and `Shutdown` (`net.Socket`), and `send_all` and `recv_exact` over the `Net` effect, whose own operations are called through it (`Net.connect(host, port)`); tests get an in-memory network. IP addresses are values too: `net.parse_ip("2001:db8::1")` gives an `IpAddr`, and `format_ip` writes the canonical text of RFC 5952 |
| `std/uuid` | RFC 9562 identifiers: `uuid.v4()` (random), `uuid.v7()` (time-ordered), `parse` and `format` of the canonical text |
| `std/process` | running other programs: `output`, `status` and `success` over the `Proc` effect (above); tests cannot start processes |
| `std/bytes`, `std/encoding/*`, `std/hash`, `std/json` | binary data and formats (above) |
| `std/c` | C's platform-dependent types (`c_int`, `c_long`, ...) for [foreign declarations](14-interop.md) |

A short example of `std/cli` and `std/math` together:

```gamma
cli :: import "std/cli"
math :: import "std/math"

main :: fn() needs Out {
    opts := [_]cli.Opt(
        cli.Opt(short: 'v', long: "verbose", help: "print more"),
        cli.Opt(short: 'o', long: "output", value: "file", help: "where to write"),
    );
    given := [_]string("-vo", "out.txt", "input.gm", "--colour");
    for a in cli.parse(given[..], opts[..]) {
        match a {
            .Opt(o) => print("option {} value '{}'\n", opts[o.index].long, o.value),
            .Pos(p) => print("file {}\n", p),
            .Unknown(u) => print("unknown {}\n", u),
            .MissingValue(i) => print("--{} needs a value\n", opts[i].long),
            .UnexpectedValue(i) => print("--{} takes no value\n", opts[i].long),
        }
    }
    print("{:.4} {:.4} {}\n", math.sin(1.0), math.exp(1.0), math.pow(2.0, 10.0))
}
```

When you reach for something the library does not have, check [§22](../../gamma-spec.md#22-the-standard-library-scope-and-admission): it lists the domains the library serves and how deep each goes (its starter programs and its ceiling), and what is left to packages.

## Summary

- The core is in every module; everything else is `import "std/<module>"`, one subject per module.
- Text and bytes go into your buffers or `List(u8)`; allocation shows in signatures; failures are values with positions.
- `print`, `@write`, `List.write` and `str.format` share one template language; `std/fmt` adds presentations the templates leave out.
- Builtin methods cover numbers, slices and strings; `std/str`, `std/text`, `std/regex`, `std/path` and `std/bytes` cover the rest of text and data.
- Files, time, randomness, logging and standard input are effects, so tests substitute them; `std/glob` finds files by pattern.
- Containers capture their allocator; sequences are iterators.
- `std/hash`, `std/json`, `std/toml`, `std/csv` and `std/compress` cover checksums, digests, JSON, TOML, CSV and gzip; `std/stats` descriptive statistics; `std/big` integers of any size; `std/url`, `std/http` and `std/term` the web and the terminal; `std/image` pixels and image files; cryptography proper stays in packages.
