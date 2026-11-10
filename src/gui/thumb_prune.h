/* thumb_prune - which files of the thumbnail cache go. The cache
 * (%APPDATA%\RetroArchiver\thumbs, imgdec.h) is only a convenience and was
 * never emptied: at startup the thumbnails not shown for THUMB_KEEP_DAYS go,
 * and then the least recently shown ones until the rest is within
 * THUMB_MAX_BYTES. Only files with a name this cache writes are ever
 * considered. Portable: the choice is tested with the core, the listing and
 * the deleting are in imgdec.c. */
#ifndef RA_THUMB_PRUNE_H
#define RA_THUMB_PRUNE_H

#define THUMB_KEEP_DAYS 180
#define THUMB_MAX_BYTES (200LL * 1024 * 1024)
/* a thumbnail read from the cache is marked as shown now, but not more
 * often than this: one write a day at most for each */
#define THUMB_TOUCH_S   (24 * 60 * 60)

typedef struct {
    char name[96];              /* the file, without its folder */
    long long size;
    long long age_s;            /* seconds since it was written or last shown */
    int drop;                   /* set by thumb_prune_plan: 1 it goes */
} thumb_file;

/* 1 if name is one this cache writes: 64 hex digits, '-', the size in
 * pixels, ".bmp", or the same with ".tmp" after it (a write cut halfway) */
int  thumb_cache_name(const char *name);
/* marks what goes; sorts f, most recently shown first. Returns how many go */
int  thumb_prune_plan(thumb_file *f, int n, long long max_age_s, long long max_bytes);

#endif
