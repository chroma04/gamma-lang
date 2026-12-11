# Module `std/stats`

[All modules](index.md)

Descriptive statistics of `f64` samples: a running summary (count, mean, variance,
extremes), quantiles, histograms, correlation and least-squares lines, and the normal
distribution's CDF and quantile function for confidence intervals.

```gamma test
stats :: import "std/stats"

test "summary and quantiles" {
    xs := [_]f64(4, 1, 3, 2, 5);
    s := stats.summarize(xs[..]);
    expect_eq(s.count, 5);
    expect_eq(s.mean(), 3.0);
    expect_eq(s.variance(), 2.5);                // the sample variance, n - 1
    xs[..].sort();
    expect_eq(stats.median(xs[..]), 3.0);
    expect_eq(stats.quantile(xs[..], 0.25), 2.0)
}
```

The summary is computed in one pass with Welford's method, which stays accurate where
the textbook formula (the mean of squares minus the square of the mean) cancels away
every digit, and two summaries merge, so samples can be summarized in parallel. Sums
are compensated (Neumaier), so adding many values of different sizes loses nothing to
rounding order. Statistics of no data, and those that need two values, are `null`
rather than NaN; a NaN in the data gives NaN results.

## Structs

### `Summary`

```gamma
Summary :: struct {
    pub count: u64 = 0,
    pub min: f64 = 0,
    pub max: f64 = 0,
    // private fields omitted
}
```

Count, mean, spread and extremes of the values added so far. Start one with
`summary()` and `add` values, or make one from a slice with `summarize`.

Fields:

- `min`: The smallest and largest values; meaningless while `count` is 0.

### `Line`

```gamma
Line :: struct {
    pub slope: f64,
    pub intercept: f64,
}
```

A straight line `y = slope · x + intercept`.

## Functions

### `summary`

```gamma
summary :: fn() -> Summary
```

A summary of no values.

### `add`

```gamma
add :: fn(s: ^Summary, x: f64)
```

Adds the value `x` to `s`.

### `merge`

```gamma
merge :: fn(s: ^Summary, other: Summary)
```

Adds the values summarized by `other` to `s` (Chan's parallel formula), as if each had
been added to `s`.

### `summarize`

```gamma
summarize :: fn(xs: []const f64) -> Summary
```

The summary of the values of `xs`.

### `mean`

```gamma
mean :: fn(s: Summary) -> ?f64
```

The arithmetic mean, or `null` if no value was added.

### `variance`

```gamma
variance :: fn(s: Summary) -> ?f64
```

The sample variance (with Bessel's correction: the sum of squared deviations over
`count - 1`), or `null` for fewer than two values. This estimates the variance of the
population the values were drawn from.

### `population_variance`

```gamma
population_variance :: fn(s: Summary) -> ?f64
```

The variance of the values themselves (over `count`), or `null` if there are none.

### `stddev`

```gamma
stddev :: fn(s: Summary) -> ?f64
```

The sample standard deviation, the square root of `variance`.

### `std_error`

```gamma
std_error :: fn(s: Summary) -> ?f64
```

The standard error of the mean, `stddev / sqrt(count)`: how far the mean is likely to be
from the population's.

### `confidence_interval`

```gamma
confidence_interval :: fn(s: Summary, level: f64 = 0.95) -> ?struct { lo: f64, hi: f64 }
```

The interval that holds the population mean with probability `level` (0.95 by default),
by the normal approximation: `mean ± z · std_error` with `z = normal_quantile((1 + level)
/ 2)`. It needs two values or more, and is accurate when there are many (some 30 or more)
or the values are normally distributed with a known spread. `level` must be strictly
between 0 and 1.

### `sum`

```gamma
sum :: fn(xs: []const f64) -> f64
```

The sum of `xs`, compensated (Neumaier) so that the result is as if computed with
twice the precision and rounded once, whatever the order of the values.

### `quantile`

```gamma
quantile :: fn(sorted: []const f64, p: f64) -> ?f64
```

The `p`-quantile of `sorted`, which must be in ascending order (as `sorted.sort()`
leaves it; the order is not checked), or `null` if it is empty. Between two values the
result is interpolated linearly: the quantile is the value at position `p · (n - 1)`,
the definition used by R's default and NumPy's. `p` is from 0 (the minimum) to 1 (the
maximum); `0.9` is the 90th percentile.

### `median`

```gamma
median :: fn(sorted: []const f64) -> ?f64
```

The median of `sorted` (ascending, as for `quantile`): the middle value, or the mean of
the two middle values; `null` if it is empty.

### `histogram`

```gamma
histogram :: fn(xs: []const f64, lo, hi: f64, counts: []u64) -> struct { below: u64, above: u64 }
```

Counts the values of `xs` in `counts.len` equal bins spanning `[lo, hi)`: a value `x`
goes to bin `(x - lo) / (hi - lo) · counts.len`, rounded down. `counts` is cleared
first. Values outside the range, and NaNs, are not binned; their numbers are returned.
`lo` must be below `hi`, and `counts` not empty.

### `correlation`

```gamma
correlation :: fn(xs, ys: []const f64) -> ?f64
```

Pearson's correlation coefficient of the pairs `(xs[i], ys[i])`, from -1 to 1; `null`
if there are fewer than two pairs or either sample is constant. The samples must have
the same length.

### `at`

```gamma
at :: fn(l: Line, x: f64) -> f64
```

The value of the line at `x`.

### `fit_line`

```gamma
fit_line :: fn(xs, ys: []const f64) -> ?Line
```

The least-squares line through the points `(xs[i], ys[i])`: the one that minimizes the
sum of squared vertical distances. `null` if there are fewer than two points or every
`x` is the same. The samples must have the same length.

### `normal_cdf`

```gamma
normal_cdf :: fn(x: f64) -> f64
```

The probability that a standard normal variable is at most `x`.

### `normal_quantile`

```gamma
normal_quantile :: fn(p: f64) -> f64
```

The quantile function of the standard normal distribution, the inverse of
`normal_cdf`: the `x` with `normal_cdf(x) = p`, for `p` strictly between 0 and 1
(`normal_quantile(0.975)` is 1.95996…). Accurate to a few units in the last place.
