#include <errno.h>
#include <limits.h>
#include "unit.h"
#include "core/crt64.h"

void test_crt64(void)
{
    const char *s; char *e;

    CHECK(ra_strtoull("  4294967296x", &e, 10) == 4294967296ULL && *e == 'x');
    CHECK(ra_strtoull("1A2b\r\n", &e, 16) == 0x1a2b && *e == '\r');
    CHECK(ra_strtoull("0x1f", &e, 16) == 0x1f && !*e);
    CHECK(ra_strtoull("0x1f", &e, 0) == 0x1f && !*e);
    CHECK(ra_strtoull("017", &e, 0) == 017 && !*e);
    CHECK(ra_strtoull("0", &e, 0) == 0 && !*e);
    /* "0x" without hex digits: only the 0 is a number */
    s = "0xg";
    CHECK(ra_strtoull(s, &e, 16) == 0 && e == s + 1);
    CHECK(ra_strtoull("18446744073709551615", &e, 10) == ULLONG_MAX && !*e);
    errno = 0;
    CHECK(ra_strtoull("18446744073709551616z", &e, 10) == ULLONG_MAX && *e == 'z' && errno == ERANGE);
    /* like strtoull: a minus negates in unsigned arithmetic */
    CHECK(ra_strtoull("-1", &e, 10) == ULLONG_MAX && !*e);
    s = " +";
    CHECK(ra_strtoull(s, &e, 10) == 0 && e == s);
    s = "zz";
    CHECK(ra_strtoull(s, NULL, 36) == 35 * 36 + 35);

    CHECK(ra_strtoll("-9223372036854775808", &e, 10) == LLONG_MIN && !*e);
    CHECK(ra_strtoll("9223372036854775807", &e, 10) == LLONG_MAX && !*e);
    errno = 0;
    CHECK(ra_strtoll("9223372036854775808", &e, 10) == LLONG_MAX && errno == ERANGE);
    errno = 0;
    CHECK(ra_strtoll("-9223372036854775809", &e, 10) == LLONG_MIN && errno == ERANGE);
    CHECK(ra_strtoll("\t-42;", &e, 10) == -42 && *e == ';');
    s = "-";
    CHECK(ra_strtoll(s, &e, 10) == 0 && e == s);
}
