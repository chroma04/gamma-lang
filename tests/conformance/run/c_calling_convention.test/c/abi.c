#include <stdint.h>
/* The functions of Gamma that these call have the same types there under other names, which
   Clang's check of calls through pointers takes for different ones. */
#ifdef __clang__
#define CALLS_GAMMA __attribute__((no_sanitize("function")))
#else
#define CALLS_GAMMA
#endif

typedef struct { float x, y; } V2;
typedef struct { float x, y, z; } V3;
typedef struct { float a[4]; } V4;
typedef struct { double x, y, z; } D3;
typedef struct { uint8_t a; uint16_t b; } Small;
typedef struct { int32_t a, b, c; } S12;
typedef struct { int64_t a, b, c; } Big;
typedef struct { double d; int32_t i; } DI;
typedef double Mix(int32_t, V3, double, Small, Big, S12, V4, float, int64_t, Big, V2, DI, int8_t, V3, float);
double abi_mix(int32_t a, V3 v, double d, Small s, Big b, S12 c, V4 w, float f, int64_t l, Big b2, V2 o, DI di, int8_t k, V3 v2, float last) {
    return a + 2 * v.x + 3 * v.y + 5 * v.z + 7 * d + 11 * s.a + 13 * s.b + 17 * b.a + 19 * b.b + 23 * b.c + 29 * c.a + 31 * c.b + 37 * c.c
        + 41 * w.a[0] + 43 * w.a[1] + 47 * w.a[2] + 53 * w.a[3] + 59 * f + 61 * l + 67 * b2.a + 71 * b2.b + 73 * b2.c + 79 * o.x + 83 * o.y
        + 89 * di.d + 97 * di.i + 101 * k + 103 * v2.x + 107 * v2.y + 109 * v2.z + 113 * last;
}
CALLS_GAMMA double abi_call_mix(Mix *f) {
    return f(-1, (V3){1, 2, 3}, 4, (Small){5, 6}, (Big){7, 8, 9}, (S12){10, -11, 12}, (V4){{13, 14, 15, 16}}, 17, 18, (Big){19, 20, 21}, (V2){22, 23}, (DI){24, -25}, -26, (V3){27, 28, 29}, 30);
}
V2 abi_v2(V2 v, float k) { return (V2){v.x * k, v.y + k}; }
V3 abi_v3(V3 v, float k) { return (V3){v.x * k, v.y + k, v.z - k}; }
V4 abi_v4(V4 v, float k) { return (V4){{v.a[0] * k, v.a[1] + k, v.a[2] - k, k}}; }
D3 abi_d3(D3 v, double k) { return (D3){v.x * k, v.y + k, v.z - k}; }
Small abi_small(Small s) { return (Small){s.a + 1, s.b + 1}; }
S12 abi_s12(S12 s) { s.a++; s.b--; s.c *= 2; return s; }
Big abi_big(Big s) { s.a++; s.b--; s.c *= 2; return s; }
DI abi_di(DI s) { s.d /= 2; s.i = -s.i; return s; }
/* Each callback must give what the C function above gives. */
CALLS_GAMMA int abi_check(V2 (*f2)(V2, float), V3 (*f3)(V3, float), V4 (*f4)(V4, float), D3 (*fd)(D3, double), Small (*fs)(Small), S12 (*f12)(S12), Big (*fb)(Big), DI (*fdi)(DI)) {
    int bad = 0;
    V2 a = f2((V2){1, 2}, 3), a2 = abi_v2((V2){1, 2}, 3);
    bad |= (a.x != a2.x || a.y != a2.y) << 0;
    V3 b = f3((V3){1, 2, 3}, 4), b2 = abi_v3((V3){1, 2, 3}, 4);
    bad |= (b.x != b2.x || b.y != b2.y || b.z != b2.z) << 1;
    V4 c = f4((V4){{1, 2, 3, 4}}, 5), c2 = abi_v4((V4){{1, 2, 3, 4}}, 5);
    for (int k = 0; k < 4; k++) bad |= (c.a[k] != c2.a[k]) << 2;
    D3 d = fd((D3){1, 2, 3}, 6), d2 = abi_d3((D3){1, 2, 3}, 6);
    bad |= (d.x != d2.x || d.y != d2.y || d.z != d2.z) << 3;
    Small e = fs((Small){255, 7}), e2 = abi_small((Small){255, 7});
    bad |= (e.a != e2.a || e.b != e2.b) << 4;
    S12 s = {1, -2, 3}, g = f12(s), g2 = abi_s12(s);
    bad |= (g.a != g2.a || g.b != g2.b || g.c != g2.c || s.a != 1) << 5;
    Big h = {1, -2, 3}, i = fb(h), i2 = abi_big(h);
    bad |= (i.a != i2.a || i.b != i2.b || i.c != i2.c || h.a != 1) << 6;
    DI j = fdi((DI){5, 6}), j2 = abi_di((DI){5, 6});
    bad |= (j.d != j2.d || j.i != j2.i) << 7;
    return bad;
}
