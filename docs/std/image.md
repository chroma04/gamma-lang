# Module `std/image`

[All modules](index.md)

Images in memory and on disk: a buffer of RGBA pixels, drawing of lines, rectangles
and circles, conversion to grayscale and scaling, and the PNG and Netpbm file formats.

```gamma test
image :: import "std/image"

test "draw, save and load" {
    img := ok(image.new(40, 30, image.WHITE));
    defer img.deinit();
    img.fill_rect(5, 5, 10, 10, image.rgb(200, 30, 30));
    img.line(0, 29, 39, 0, image.BLACK);
    img.circle(25, 15, 8, image.rgb(0, 0, 255));
    expect_eq(img.get(7, 7), image.rgb(200, 30, 30));

    png := list(u8);
    defer png.deinit();
    img.write_png(&png);                    // bytes of a .png file
    back := ok(image.read(png.items));          // PNG or Netpbm, by its signature
    defer back.deinit();
    expect(back.pixels is img.pixels)
}
```

An `Image` is `width` × `height` pixels in `pixels`, row by row from the top left; each
`Color` is 8-bit red, green, blue and alpha (opacity, 255 = opaque), not premultiplied,
in the sRGB space every common format assumes. Coordinates of drawing functions are
signed: what falls outside the image is clipped, so a shape may be partly off it.
Drawing with a color whose alpha is below 255 blends it over what is there.

Files are bytes in memory: `read` takes what `fs.read_all` gave, and `write` (in the
format a file name's extension asks for, `format_of`) and the `write_…` functions
append to a `List(u8)` you write with `fs.write_all`. `read` decodes every
PNG (all color types and bit depths, palettes, transparency, interlacing) and the six
Netpbm formats (`P1`–`P6`); 16-bit samples are reduced to 8 bits and gamma, color
profiles and text chunks are ignored. Writing gives 8-bit PNG (RGB when every pixel is
opaque, else RGBA), PPM and PGM.

Left out (spec §22.2): text, antialiasing, vector graphics, color management and the
other formats (JPEG, GIF, WebP).

## Structs

### `Color`

```gamma
Color :: struct {
    pub r: u8,
    pub g: u8,
    pub b: u8,
    pub a: u8 = 255,
}
```

One pixel: red, green, blue and alpha, from 0 to 255.

### `Image`

```gamma
Image :: struct {
    pub width: usize,
    pub height: usize,
    pub pixels: []Color,
    // private fields omitted
}
```

A rectangle of pixels. It keeps the allocator it was created with, so it must be
released with `deinit`.

Fields:

- `pixels`: `width * height` pixels, row by row: the pixel at (x, y) is `pixels[y * width + x]`.

## Enums

### `Error`

```gamma
Error :: enum {
    UnknownFormat,
    Malformed(usize),
    Unsupported(usize),
    Compressed(compress.Error),
    TooLarge,
}
```

Why an image could not be created or read. Offsets count bytes from the start of the
file.

Variants:

- `UnknownFormat`: The data starts with neither the PNG signature nor a Netpbm magic number.
- `Malformed`: Malformed data at this offset: a chunk or header that breaks the format's rules, a
  checksum that does not match, or data that ends early.
- `Unsupported`: Valid data using something this module does not read, at this offset: a PNG
  chunk marked critical that the PNG specification does not define.
- `Compressed`: The compressed pixel data of a PNG file is not valid zlib data.
- `TooLarge`: The image's size, `width * height` pixels, does not fit in memory.

### `Format`

```gamma
Format :: enum {
    Png,
    Ppm,
    Pgm,
}
```

A file format `write` can produce.

## Type aliases

### `BLACK`

```gamma
BLACK :: Color(r: 0, g: 0, b: 0)
```

Opaque black.

### `WHITE`

```gamma
WHITE :: Color(r: 255, g: 255, b: 255)
```

Opaque white.

### `TRANSPARENT`

```gamma
TRANSPARENT :: Color(r: 0, g: 0, b: 0, a: 0)
```

Fully transparent (alpha 0), the default fill of `new`.

## Functions

### `rgb`

```gamma
rgb :: fn(r, g, b: u8) -> Color
```

An opaque color.

### `rgba`

```gamma
rgba :: fn(r, g, b, a: u8) -> Color
```

A color with opacity `a` (0 = transparent, 255 = opaque).

### `new`

```gamma
new :: fn(width, height: usize, fill: Color = TRANSPARENT) -> Error!Image needs Alloc
```

An image of `width` × `height` pixels of the color `fill`, using the current allocator.

### `deinit`

```gamma
#invalidates(img)
deinit :: fn(img: ^Image)
```

Releases the image's pixels.

### `clone`

```gamma
clone :: fn(img: ^const Image) -> Error!Image needs Alloc
```

A copy of the image, using the current allocator.

### `get`

```gamma
get :: fn(img: ^const Image, x, y: usize) -> Color
```

The pixel at (`x`, `y`), which must be inside the image.

### `set`

```gamma
set :: fn(img: ^Image, x, y: usize, c: Color)
```

Sets the pixel at (`x`, `y`), which must be inside the image, to `c` exactly (no
blending).

### `fill`

```gamma
fill :: fn(img: ^Image, c: Color)
```

Sets every pixel to `c`.

### `plot`

```gamma
plot :: fn(img: ^Image, x, y: i64, c: Color)
```

Draws `c` at (`x`, `y`) if that is inside the image, blending it over the pixel there.

### `line`

```gamma
line :: fn(img: ^Image, x0, y0, x1, y1: i64, c: Color)
```

Draws a straight line from (`x0`, `y0`) to (`x1`, `y1`), both ends included, one pixel
wide (Bresenham's algorithm).

### `rect`

```gamma
rect :: fn(img: ^Image, x, y, w, h: i64, c: Color)
```

Draws the outline of the rectangle with top left corner (`x`, `y`), `w` pixels wide
and `h` high.

### `fill_rect`

```gamma
fill_rect :: fn(img: ^Image, x, y, w, h: i64, c: Color)
```

Fills the rectangle with top left corner (`x`, `y`), `w` pixels wide and `h` high.

### `circle`

```gamma
circle :: fn(img: ^Image, cx, cy, r: i64, c: Color)
```

Draws the outline of the circle of radius `r` around (`cx`, `cy`) (the midpoint
algorithm). Each pixel of the outline is drawn once, so a translucent color blends
evenly.

### `fill_circle`

```gamma
fill_circle :: fn(img: ^Image, cx, cy, r: i64, c: Color)
```

Fills the circle of radius `r` around (`cx`, `cy`): the pixels whose centers are at
most `r` from it.

### `luma`

```gamma
luma :: fn(c: Color) -> u8
```

The luma of `c` (ITU-R BT.601 weights, as most tools use), rounded.

### `grayscale`

```gamma
grayscale :: fn(img: ^Image)
```

Turns every pixel gray: its red, green and blue all become its `luma`; alpha is kept.

### `scale`

```gamma
scale :: fn(img: ^const Image, width, height: usize) -> Error!Image needs Alloc
```

A copy of the image scaled to `width` × `height` (both at least 1), using the current
allocator. Each new pixel averages the source pixels its area covers, so shrinking
does not alias; enlarging repeats pixels.

### `format_of`

```gamma
format_of :: fn(path: string) -> ?Format
```

The format the extension of the file name `path` names (`.png`, `.ppm` or `.pgm`, in
any case), or null for any other.

### `write`

```gamma
write :: fn(img: ^const Image, out: ^List(u8), f: Format) needs Alloc
```

Appends the image as a file in format `f` to `out`, with the defaults of
`write_png`, `write_ppm` and `write_pgm`.

### `read`

```gamma
read :: fn(data: []const u8) -> Error!Image needs Alloc
```

Decodes a PNG or Netpbm file, recognized by its first bytes.

### `read_netpbm`

```gamma
read_netpbm :: fn(data: []const u8) -> Error!Image needs Alloc
```

Decodes a Netpbm file: PBM (`P1`, `P4`), PGM (`P2`, `P5`) or PPM (`P3`, `P6`), with any
maximum sample value up to 65535 (scaled to 0..255). Only the first image of a file
that holds several is read.

### `write_ppm`

```gamma
write_ppm :: fn(img: ^const Image, out: ^List(u8), plain: bool = false) needs Alloc
```

Appends the image as a PPM file (color, 8 bits per sample) to `out`: raw (`P6`), or
plain text (`P3`) if `plain`. Alpha is dropped.

### `write_pgm`

```gamma
write_pgm :: fn(img: ^const Image, out: ^List(u8), plain: bool = false) needs Alloc
```

Appends the image as a PGM file (gray, 8 bits per sample: each pixel's `luma`) to
`out`: raw (`P5`), or plain text (`P2`) if `plain`. Alpha is dropped.

### `write_png`

```gamma
write_png :: fn(img: ^const Image, out: ^List(u8), level: u8 = 6) needs Alloc
```

Appends the image as a PNG file to `out`: 8 bits per sample, RGB if every pixel is
opaque and RGBA otherwise, not interlaced, compressed at `level` 0 to 9 (zlib's
levels). Each row is filtered with the filter that minimizes the sum of its absolute
differences, as libpng does by default.

### `read_png`

```gamma
read_png :: fn(data: []const u8) -> Error!Image needs Alloc
```

Decodes a PNG file.
