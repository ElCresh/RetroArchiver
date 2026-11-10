#include "unit.h"
#include "gui/thumb_prune.h"

#define SHA "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define DAY (24LL * 60 * 60)

static void add(thumb_file *f, int i, const char *name, long long size, long long age)
{
    memset(&f[i], 0, sizeof(f[i]));
    snprintf(f[i].name, sizeof(f[i].name), "%s", name);
    f[i].size = size; f[i].age_s = age;
}

static const thumb_file *named(const thumb_file *f, int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++) if (!strcmp(f[i].name, name)) return &f[i];
    return NULL;
}

void test_thumb_prune(void)
{
    thumb_file f[6];

    /* only the names the cache writes are its own */
    CHECK(thumb_cache_name(SHA "-96.bmp"));
    CHECK(thumb_cache_name(SHA "-128.bmp.tmp"));
    CHECK(!thumb_cache_name(SHA ".bmp"));
    CHECK(!thumb_cache_name(SHA "-.bmp"));
    CHECK(!thumb_cache_name(SHA "-96.jpg"));
    CHECK(!thumb_cache_name("notes.txt"));
    CHECK(!thumb_cache_name("0123-96.bmp"));
    CHECK(!thumb_cache_name("X123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef-96.bmp"));
    CHECK(!thumb_cache_name(SHA "-96.bmp.bak"));

    /* not shown for too long: it goes whatever the room */
    add(f, 0, "old", 100, 200 * DAY);
    add(f, 1, "recent", 100, 2 * DAY);
    add(f, 2, "today", 100, 60);
    CHECK(thumb_prune_plan(f, 3, 180 * DAY, 1000000) == 1);
    CHECK(named(f, 3, "old")->drop && !named(f, 3, "recent")->drop && !named(f, 3, "today")->drop);
    CHECK(!strcmp(f[0].name, "today"));             /* most recently shown first */

    /* too many: the least recently shown go until the rest fits */
    add(f, 0, "a", 400, 5 * DAY);
    add(f, 1, "b", 400, 1 * DAY);
    add(f, 2, "c", 400, 3 * DAY);
    add(f, 3, "d", 400, 9 * DAY);
    CHECK(thumb_prune_plan(f, 4, 180 * DAY, 1000) == 2);
    CHECK(!named(f, 4, "b")->drop && !named(f, 4, "c")->drop);
    CHECK(named(f, 4, "a")->drop && named(f, 4, "d")->drop);

    /* a write cut halfway goes after an hour, not while it may be under way */
    add(f, 0, "x.bmp.tmp", 10, 30);
    add(f, 1, "y.bmp.tmp", 10, 2 * 3600);
    CHECK(thumb_prune_plan(f, 2, 180 * DAY, 1000) == 1);
    CHECK(!named(f, 2, "x.bmp.tmp")->drop && named(f, 2, "y.bmp.tmp")->drop);

    CHECK(thumb_prune_plan(f, 0, 180 * DAY, 1000) == 0);
}
