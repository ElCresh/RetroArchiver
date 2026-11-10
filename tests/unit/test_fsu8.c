#include "unit.h"
#include <stdlib.h>
#include "core/fsu8.h"
#include "core/strbuf.h"

static int seen;

static void count(void *ctx, const char *name, int isdir)
{
    (void)ctx;
    if (!strcmp(name, "citt\xc3\xa0.txt") && !isdir) seen++;
}

typedef struct { int files, dirs; char last[1024]; } long_seen;
static void long_entry(void *c, const char *name, int isdir)
{
    long_seen *s = (long_seen *)c;
    if (isdir) s->dirs++; else s->files++;
    (void)name;
}
static void long_file(void *c, const char *rel)
{
    long_seen *s = (long_seen *)c;
    s->files++;
    str_copy(s->last, sizeof(s->last), rel);
}
static void long_scan(void *c, const char *name, int isdir, long long size, long long stamp)
{
    long_seen *s = (long_seen *)c;
    (void)name; (void)stamp;
    if (!isdir && size == 9) s->files++;
}

/* a tree deeper than the 260 characters of Windows: made, written, listed,
 * renamed and removed like any other */
static void long_paths(void)
{
    static const char seg[] = "a-folder-name-of-fifty-characters-0123456789-abcde";
    char dir[1024], deep[1024], file[1024], moved[1024], top2[1024]; long_seen s; FILE *f; char buf[16]; int i;
    u8_rmtree("tmp_unit/long");
    u8_rmtree("tmp_unit/long2");
    str_copy(dir, sizeof(dir), "tmp_unit/long");
    for (i = 0; i < 7; i++) { u8_join(deep, sizeof(deep), dir, seg); str_copy(dir, sizeof(dir), deep); }
    CHECK(strlen(dir) > 350 && u8_full_len(dir) > 350);
    CHECK(u8_mkdirs(dir) == 0);
    CHECK(u8_isdir(dir) && u8_exists(dir));
    CHECK(u8_mkdir(dir) == 0);                  /* already there */
    u8_join(file, sizeof(file), dir, "a file with a long enough name.bin");
    f = u8_fopen(file, "wb");
    CHECK(f != NULL);
    if (f) { fputs("long path", f); fclose(f); }
    CHECK(u8_exists(file) && !u8_isdir(file));
    CHECK(u8_filesize(file) == 9);
    CHECK(u8_mtime(file) > 0);
    f = u8_fopen(file, "rb");
    CHECK(f != NULL);
    if (f) { CHECK(fread(buf, 1, 9, f) == 9 && !memcmp(buf, "long path", 9)); fclose(f); }
    memset(&s, 0, sizeof(s));
    CHECK(u8_listdir(dir, long_entry, &s) == 0 && s.files == 1 && s.dirs == 0);
    memset(&s, 0, sizeof(s));
    CHECK(u8_scandir(dir, long_scan, &s) == 0 && s.files == 1);
    memset(&s, 0, sizeof(s));
    CHECK(u8_walk("tmp_unit/long", long_file, &s) == 0 && s.files == 1);
    CHECK(strlen(s.last) > 350);
    CHECK(u8_treesize("tmp_unit/long") == 9);
    CHECK(u8_tree_long("tmp_unit/long") == 1);
    CHECK(u8_tree_long("tmp_unit") == 1 && u8_tree_long("fixtures") == 0);
    /* a file renamed where it is, over another one; then the whole tree */
    u8_join(moved, sizeof(moved), dir, "renamed, still as deep.bin");
    f = u8_fopen(moved, "wb");
    if (f) { fputs("to be replaced", f); fclose(f); }
    CHECK(u8_rename_replace(file, moved) == 0);
    CHECK(!u8_exists(file) && u8_filesize(moved) == 9);
    CHECK(u8_rename_replace("tmp_unit/long", "tmp_unit/long2") == 0);
    str_copy(top2, sizeof(top2), "tmp_unit/long2");
    for (i = 0; i < 7; i++) { u8_join(deep, sizeof(deep), top2, seg); str_copy(top2, sizeof(top2), deep); }
    u8_join(file, sizeof(file), top2, "renamed, still as deep.bin");
    CHECK(u8_filesize(file) == 9);
    CHECK(u8_remove(file) == 0 && !u8_exists(file));
    CHECK(u8_rmtree("tmp_unit/long2") == 0);
    CHECK(!u8_exists("tmp_unit/long2") && !u8_exists("tmp_unit/long"));
}

void test_fsu8(void)
{
    char p[256], q[256]; FILE *f;

    CHECK(u8_mkdir("tmp_unit") == 0);
    CHECK(u8_mkdir("tmp_unit") == 0);          /* already exists: not an error */
    u8_join(p, sizeof(p), "tmp_unit", "citt\xc3\xa0.txt");
    f = u8_fopen(p, "wb");
    CHECK(f != NULL);
    if (f) { fputs("ciao", f); fclose(f); }
    CHECK(u8_exists(p));
    CHECK(!u8_isdir(p));
    CHECK(u8_isdir("tmp_unit"));
    CHECK(u8_filesize(p) == 4);
    seen = 0;
    CHECK(u8_listdir("tmp_unit", count, NULL) == 0);
    CHECK(seen == 1);
    u8_join(q, sizeof(q), "tmp_unit", "altro.txt");
    CHECK(u8_rename_replace(p, q) == 0);
    CHECK(!u8_exists(p));
    CHECK(u8_remove(q) == 0);
    CHECK(u8_filesize(q) == -1);
    /* intermediate folders */
    CHECK(u8_mkdirs("tmp_unit/a/b/c") == 0);
    CHECK(u8_isdir("tmp_unit/a/b/c"));
    CHECK(u8_mkdirs("tmp_unit/a/b/c") == 0);
    CHECK(u8_mkdirs("tmp_unit" U8_SEP "d" U8_SEP "e" U8_SEP) == 0);
    CHECK(u8_isdir("tmp_unit/d/e"));
    f = u8_fopen("tmp_unit/file.txt", "wb");
    if (f) fclose(f);
    CHECK(u8_mkdirs("tmp_unit/file.txt") == -1);   /* a file in its place */
    u8_remove("tmp_unit/file.txt");
    /* text for the console: on Windows in its code page, elsewhere as is */
    {
        char *c = u8_to_cp("Citt\xc3\xa0 \xe2\x82\xac", 850);
#ifdef _WIN32
        CHECK(c && !strcmp(c, "Citt\x85 ?"));       /* accented a in 850; the euro does not exist there */
#else
        CHECK(c && !strcmp(c, "Citt\xc3\xa0 \xe2\x82\xac"));
#endif
        free(c);
    }
    u8_join(p, sizeof(p), "dir/", "x");
    CHECK_STR(p, "dir/x");
    u8_join(p, sizeof(p), "", "x");
    CHECK_STR(p, "x");
    long_paths();
}
