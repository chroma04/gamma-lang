# std modules

| Module | Description |
| --- | --- |
| [`std/arena`](arena.md) | An allocator that takes memory from a parent allocator in growing chunks and gives it all back at once (§15.2). |
| [`std/ascii`](ascii.md) | Classification and case of single bytes. |
| [`std/big`](big.md) | Arbitrary-precision integers: exact arithmetic on integers of any size, such as the factorial of 1000. |
| [`std/bytes`](bytes.md) | Reading and writing binary data. |
| [`std/c`](c.md) | C's platform-dependent types (§19.1), for declaring foreign functions. |
| [`std/cli`](cli.md) | Command-line parsing as an iterator, getopt style. |
| [`std/collections/bitset`](collections/bitset.md) | A set of small unsigned integers, one bit each. |
| [`std/collections/deque`](collections/deque.md) | A double-ended queue in a growable ring buffer. |
| [`std/collections/hash_map`](collections/hash_map.md) | A hash map, with keys hashed by the structural `@hash` and compared with `is`. |
| [`std/collections/heap`](collections/heap.md) | A binary heap, used as a priority queue. |
| [`std/collections/ordered_map`](collections/ordered_map.md) | A map that keeps its keys in order, as a B-tree. |
| [`std/collections/soa_list`](collections/soa_list.md) | A growable structure-of-arrays list: a `List` whose elements are stored by field. |
| [`std/complex`](complex.md) | Complex numbers: the type `Complex(T)` with its arithmetic, and the functions of a complex variable on `Complex(f64)`, written entirely in Gamma. |
| [`std/compress`](compress.md) | DEFLATE compression (RFC 1951) and its two common wrappers, zlib (RFC 1950) and gzip (RFC 1952): what `.gz` files, PNG images and HTTP's `Content-Encoding: gzip` use. |
| [`std/csv`](csv.md) | Comma-separated values as in RFC 4180: records of fields separated by a delimiter, fields in double quotes when they hold the delimiter, a quote or a line break, and a quote inside a quoted field written twice. |
| [`std/encoding/base64`](encoding/base64.md) | Base64 as in RFC 4648, with the standard alphabet (section 4) or the URL and filename safe one (section 5), with or without `=` padding. |
| [`std/encoding/hex`](encoding/hex.md) | Base16 as in RFC 4648 section 8, two hexadecimal digits per byte. |
| [`std/fiber`](fiber.md) | A cooperative round-robin scheduler for fibers (§14). |
| [`std/fiber/channel`](fiber/channel.md) | A bounded channel between the tasks of a `std/fiber` scheduler. |
| [`std/fiber/generator`](fiber/generator.md) | Pull-style generators: advance iterators by hand, in lockstep. |
| [`std/fiber/waiters`](fiber/waiters.md) | The queue of waiting tasks of std/fiber, which re-exports it. |
| [`std/fixed_buffer`](fixed_buffer.md) | An allocator over a buffer the caller owns (§15.2). |
| [`std/fmt`](fmt.md) | Number formatting into caller-provided buffers. |
| [`std/fs`](fs.md) | Whole-file operations over the `Fs` effect (§21.7). |
| [`std/glob`](glob.md) | Glob patterns: the wildcards of shells (`*.txt`, `src/**/*.gm`), to match paths and to find the files that match. |
| [`std/hash`](hash.md) | Fixed, unkeyed digests and checksums for integrity checks. |
| [`std/hash/adler32`](hash/adler32.md) | The Adler-32 checksum of RFC 1950, as used by zlib: two sums modulo 65521, the first of the bytes plus one and the second of the first's running values. |
| [`std/hash/crc32`](hash/crc32.md) | The CRC-32 of ISO-HDLC (ISO 3309, ITU-T V.42), as used by zlib, gzip, PNG and Ethernet: reflected polynomial 0xEDB88320, initial value 0xFFFFFFFF, final exclusive-or 0xFFFFFFFF. |
| [`std/hash/sha256`](hash/sha256.md) | SHA-256 as in FIPS 180-4. |
| [`std/http`](http.md) | HTTP/1.1 (RFC 9110, RFC 9112) over plain TCP: a client that sends a request and reads the reply, and a server that answers requests with a function of yours. |
| [`std/image`](image.md) | Images in memory and on disk: a buffer of RGBA pixels, drawing of lines, rectangles and circles, conversion to grayscale and scaling, and the PNG and Netpbm file formats. |
| [`std/io`](io.md) | Reading lines from `In`, and handlers that connect `In` and `Out` to files and strings, so code written against the ambient effects works on any of them. |
| [`std/json`](json.md) | JSON as in RFC 8259 (and ECMA-404): a parser into a value tree, and a writer. |
| [`std/log`](log.md) | Logging as an effect. |
| [`std/math`](math.md) | Elementary functions on `f64`, written entirely in Gamma. |
| [`std/net`](net.md) | Helpers over the `Net` effect (§21.7) for TCP connections. |
| [`std/path`](path.md) | POSIX path strings, with `/` as the separator. |
| [`std/process`](process.md) | Running other programs over the `Proc` effect (§21.7). |
| [`std/random`](random.md) | A fast seedable generator, and helpers that draw from `Rand`. |
| [`std/regex`](regex.md) | Regular expressions in the syntax of RE2 (and of Go's `regexp`), matched in time linear in the length of the text: no pattern makes matching slow. |
| [`std/stats`](stats.md) | Descriptive statistics of `f64` samples: a running summary (count, mean, variance, extremes), quantiles, histograms, correlation and least-squares lines, and the normal distribution's CDF and quantile function for confidence intervals. |
| [`std/str`](str.md) | Byte-oriented string utilities. |
| [`std/term`](term.md) | Terminal text styles (colors, bold, underline, …) and basic cursor and screen control, as ANSI escape sequences (ECMA-48 SGR and CSI), which every current terminal accepts. |
| [`std/text`](text.md) | Unicode text segmentation, and UTF-8 and UTF-16 encoding of scalar values. |
| [`std/thread`](thread.md) | Threads and the synchronization built on futexes (§19.6). |
| [`std/thread/wait_group`](thread/wait_group.md) | The wait group of std/thread, which re-exports it. |
| [`std/time`](time.md) | Calendar dates and times, RFC 3339 text, and durations as text. |
| [`std/time/zone`](time/zone.md) | Time zones: converting between UTC and local civil time with TZif data. |
| [`std/toml`](toml.md) | TOML 1.0 (toml.io/en/v1.0.0), the configuration format: a parser into a tree of values, and a writer. |
| [`std/url`](url.md) | URLs as in RFC 3986: parsing into components, percent-encoding and decoding, query strings, and resolving a relative reference against a base. |
| [`std/uuid`](uuid.md) | Universally unique identifiers as in RFC 9562: the 128-bit value, its canonical text form, and generators for versions 4 (random) and 7 (time-ordered). |
