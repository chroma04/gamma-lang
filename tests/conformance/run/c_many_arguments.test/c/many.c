/* The C side: each function weighs its arguments, so that a wrong place shows in the result. */
#include <stdarg.h>
typedef struct { signed char a; } B1; typedef struct { long long a,b,c; } Big;
double va_sum(int n, ...) { va_list v; va_start(v, n); double r = 0; r += va_arg(v,int); r = r*10 + va_arg(v,double); r = r*10+va_arg(v,long long); r=r*10+*va_arg(v,const char*); r=r*10+va_arg(v,double); r=r*10+va_arg(v,int); va_end(v); return r; }
double many(int a,int b,int c,int d,int e,int f,int g,int h, signed char i, short j, int k, signed char l, _Bool m, float n, float o, long long p, B1 q, signed char s, Big t, unsigned char u, unsigned short w, const char*x, signed char y) {
  return a+2*b+3*c+4*d+5*e+6*f+7*g+8*h+9*i+10*j+11*k+12*l+13*m+14*n+15*o+16*p+17*q.a+18*s+19*(t.a+2*t.b+3*t.c)+20*u+21*w+22*x[0]+23*y; }
typedef double F(int a,int b,int c,int d,int e,int f,int g,int h, signed char i, short j, int k, signed char l, _Bool m, float n, float o, long long p, B1 q, signed char s, Big t, unsigned char u, unsigned short w, const char*x, signed char y);
/* The structs of the function that is called have other names in Gamma's C, so to the sanitizer its type differs. */
#ifdef __clang__
__attribute__((no_sanitize("function")))
#endif
double call_many(F*f){ return f(1,2,3,4,5,6,7,8,-9,-10,11,-12,1,14,15,16,(B1){-17},-18,(Big){1,2,3},200,60000,"A",-23); }
float fl(float a,float b,float c,float d,float e,float f,float g,float h,float i,double j,float k){return i*100+(float)j*10+k;}
typedef float G(float a,float b,float c,float d,float e,float f,float g,float h,float i,double j,float k);
float call_fl(G*g){return g(1,2,3,4,5,6,7,8,9,10,11);}
__int128 w3(int a,__int128 b,int c,__int128 d,int e,__int128 f){return a+b*2+c*3+d*4+e*5+f*6;}
