#ifndef EFI_MATH_H
#define EFI_MATH_H
#define M_PI 3.14159265358979323846
#define M_PI_2 1.57079632679489661923
#define M_E 2.7182818284590452354
#define HUGE_VAL __builtin_huge_val()
#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
double sin(double); double cos(double); double tan(double);
double atan(double); double atan2(double, double); double asin(double); double acos(double);
double sqrt(double); double exp(double); double log(double); double log2(double); double log10(double);
double pow(double, double); double fabs(double); double floor(double); double ceil(double);
double round(double); double trunc(double); double fmod(double, double); double hypot(double, double);
double fmin(double, double); double fmax(double, double); double cbrt(double);
long lround(double); long long llround(double); long lrint(double);
float sinf(float); float cosf(float); float sqrtf(float); float fabsf(float); float floorf(float);
float ceilf(float); float powf(float, float); float atan2f(float, float); float fminf(float, float);
float fmaxf(float, float); float roundf(float); float expf(float); float logf(float); float fmodf(float, float);
#endif
