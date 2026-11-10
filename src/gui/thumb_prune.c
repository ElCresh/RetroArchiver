/* Which thumbnails go: see thumb_prune.h */
#include "gui/thumb_prune.h"
#include <stdlib.h>
#include <string.h>

static int hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }

int thumb_cache_name(const char *name)
{
    int i, digits = 0;
    for (i = 0; i < 64; i++) if (!hex(name[i])) return 0;
    if (name[64] != '-') return 0;
    for (i = 65; name[i] >= '0' && name[i] <= '9'; i++) digits++;
    if (!digits || digits > 5) return 0;
    return !strcmp(name + i, ".bmp") || !strcmp(name + i, ".bmp.tmp");
}

static int by_age(const void *a, const void *b)
{
    const thumb_file *x = (const thumb_file *)a, *y = (const thumb_file *)b;
    if (x->age_s != y->age_s) return x->age_s < y->age_s ? -1 : 1;
    return strcmp(x->name, y->name);
}

static int is_tmp(const char *name)
{
    size_t n = strlen(name);
    return n > 4 && !strcmp(name + n - 4, ".tmp");
}

int thumb_prune_plan(thumb_file *f, int n, long long max_age_s, long long max_bytes)
{
    long long kept = 0; int i, gone = 0;
    if (n > 1) qsort(f, (size_t)n, sizeof(*f), by_age);
    for (i = 0; i < n; i++) {
        /* a write cut halfway is of no use; one in progress is seconds old */
        if (is_tmp(f[i].name)) f[i].drop = f[i].age_s > 3600;
        else f[i].drop = f[i].age_s > max_age_s || kept + f[i].size > max_bytes;
        if (f[i].drop) gone++; else kept += f[i].size;
    }
    return gone;
}
