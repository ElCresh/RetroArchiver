#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include "crt64.h"

static int digit_of(int ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'Z') return ch - 'A' + 10;
    return 99;
}

/* the magnitude, without sign; *neg tells the sign, *over an overflow */
static unsigned long long parse(const char *str, char **end, int base, int *neg, int *over)
{
    const char *p = str;
    unsigned long long n = 0, lim;
    int d, any = 0;
    *neg = *over = 0;
    if (end) *end = (char *)str;
    if (base < 0 || base == 1 || base > 36) { errno = EINVAL; return 0; }
    while (isspace((unsigned char)*p)) p++;
    if (*p == '+' || *p == '-') *neg = *p++ == '-';
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')
        && digit_of((unsigned char)p[2]) < 16) {
        p += 2; base = 16;
    } else if (base == 0)
        base = p[0] == '0' ? 8 : 10;
    lim = ULLONG_MAX / (unsigned)base;
    for (; (d = digit_of((unsigned char)*p)) < base; p++, any = 1) {
        if (n > lim || n * (unsigned)base > ULLONG_MAX - (unsigned)d) *over = 1;
        else n = n * (unsigned)base + (unsigned)d;
    }
    if (!any) { *neg = 0; return 0; }
    if (end) *end = (char *)p;
    return n;
}

unsigned long long ra_strtoull(const char *str, char **end, int base)
{
    int neg, over;
    unsigned long long n = parse(str, end, base, &neg, &over);
    if (over) { errno = ERANGE; return ULLONG_MAX; }
    return neg ? 0 - n : n;
}

long long ra_strtoll(const char *str, char **end, int base)
{
    int neg, over;
    unsigned long long n = parse(str, end, base, &neg, &over);
    if (neg) {
        if (over || n > (unsigned long long)LLONG_MAX + 1) { errno = ERANGE; return LLONG_MIN; }
        return n ? -(long long)(n - 1) - 1 : 0;
    }
    if (over || n > LLONG_MAX) { errno = ERANGE; return LLONG_MAX; }
    return (long long)n;
}

#ifdef _WIN32
/* these replace the msvcrt imports (see crt64.h) */
unsigned long long strtoull(const char *str, char **end, int base)
{
    return ra_strtoull(str, end, base);
}

long long strtoll(const char *str, char **end, int base)
{
    return ra_strtoll(str, end, base);
}
#endif
