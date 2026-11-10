#include <stdlib.h>
#include "unit.h"
#include "core/archive.h"
#include "core/boxclean.h"
#include "core/boxown.h"
#include "core/boxtxn.h"
#include "core/fsu8.h"
#include "core/iaupload.h"
#include "core/sha256.h"
#ifndef _WIN32
#include <unistd.h>
#endif

#define OROOT "tmp_unit/own"

static void put(const char *path, const char *text)
{
    FILE *f = u8_fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

static void read_of(meta_disk *d, const char *bag, const char *file, const char *text)
{
    char p[600];
    snprintf(p, sizeof(p), "%s/%s", bag, file);
    put(p, text);
    d->nreads = 1;
    str_copy(d->status, sizeof(d->status), "clean");
    str_copy(d->master, sizeof(d->master), strrchr(file, '/') + 1);
    str_copy(d->reads[0].file, sizeof(d->reads[0].file), d->master);
    str_copy(d->reads[0].at, sizeof(d->reads[0].at), "2026-10-12T10:00:00");
    sha256_file(p, d->reads[0].sha256, &d->reads[0].bytes);
}

/* a closed bag with A.dsk, and a new read of it waiting in editing/data */
static void make_bag(const char *bag, meta_box **nb, txn_moves *m)
{
    meta_box *b = meta_new(); strbuf err; int bad; char p[600];
    sb_init(&err);
    u8_mkdirs(OROOT);
    CHECK(bag_create(bag, &err) == 0);
    str_copy(b->title, sizeof(b->title), "T");
    str_copy(b->platform, sizeof(b->platform), "X");
    b->media_expected = 1;
    read_of(meta_disk_get(b, 1), bag, "data/A.dsk", "old A");
    snprintf(p, sizeof(p), "%s/data", bag);
    CHECK(meta_save(b, p, NULL, NULL, &err) == 0);
    CHECK(bag_close(bag, b, NULL, &err, &bad) == 0);
    snprintf(p, sizeof(p), "%s/" BOXTXN_STAGE, bag);
    u8_mkdirs(p);
    read_of(meta_disk_get(b, 1), bag, BOXTXN_STAGE "/A.dsk", "new A, better");
    memset(m, 0, sizeof(*m));
    txn_add(m, "data/A.dsk", "set-aside/A.dsk.replaced");
    txn_add(m, BOXTXN_STAGE "/A.dsk", "data/A.dsk");
    *nb = b;
    sb_free(&err);
}

static int valid(const char *bag)
{
    arc_check c; strbuf err; int ok;
    sb_init(&err);
    ok = arc_verify(bag, &c, &err) == 0 && !c.changed && !c.lost && !c.extra && !bag_is_open(bag);
    sb_free(&err);
    return ok;
}

/* an edit cut at step 5 by a process of computer who (NULL: this process) */
static void crashed_edit(const char *bag, const char *who)
{
    meta_box *b; txn_moves m; strbuf err;
    sb_init(&err);
    make_bag(bag, &b, &m);
    boxown_test_computer(who);
    boxtxn_test_crash(5);
    CHECK(boxtxn_commit(bag, &m, b, NULL, NULL, NULL, NULL, &err) == -2);
    boxtxn_test_crash(0);
    boxown_test_computer(NULL);
    txn_free(&m); meta_delete(b); sb_free(&err);
}

/* a clean commit leaves no mark; two takes want two releases */
static void own_mark_comes_and_goes(void)
{
    meta_box *b; txn_moves m; strbuf err; const char *bag = OROOT "/clean";
    sb_init(&err);
    make_bag(bag, &b, &m);
    CHECK(boxown_check(bag, NULL) == BOXOWN_FREE);
    CHECK(boxown_take(bag, NULL) == 0);
    CHECK(u8_exists(OROOT "/clean/" BOXOWN_MARK));
    CHECK(boxown_check(bag, NULL) == BOXOWN_MINE);
    CHECK(boxtxn_commit(bag, &m, b, NULL, NULL, NULL, NULL, &err) == 0);
    CHECK(u8_exists(OROOT "/clean/" BOXOWN_MARK));          /* still held by the first take */
    boxown_release(bag);
    CHECK(!u8_exists(OROOT "/clean/" BOXOWN_MARK));
    CHECK(valid(bag));
    txn_free(&m); meta_delete(b); sb_free(&err);
}

/* the edit is live on another computer: nothing here touches the box */
static void foreign_fresh_is_left_alone(void)
{
    const char *bag = OROOT "/foreign"; char fin[1040]; strbuf log; boxown_info who; arc_box a; clean_plan plan;
    sb_init(&log);
    crashed_edit(bag, "OTHER-PC");
    CHECK(boxown_check(bag, &who) == BOXOWN_BUSY);
    CHECK_STR(who.computer, "OTHER-PC");
    CHECK(who.since[0] != 0);
    CHECK(boxtxn_recover(bag, NULL, NULL, fin, sizeof(fin), &log) == -1);
    CHECK(log.s && strstr(log.s, "in use on computer OTHER-PC") != NULL);
    CHECK(u8_isdir(OROOT "/foreign/" BOXTXN_DIR));          /* as the other computer left it */
    CHECK(u8_exists(OROOT "/foreign/" BOXTXN_DIR "/journal.txt"));
    CHECK(boxown_take(bag, &who) == -1);
    CHECK(arc_load(bag, &a) == 1 && a.in_use && !strcmp(a.owner, "OTHER-PC"));
    CHECK(arc_tone(&a) == TONE_WARN);
    CHECK(boxclean_plan(bag, &plan) == -1);
    CHECK(ia_box_can_upload(bag) == IA_BOX_INUSE);
    /* a second edit from here is refused before it changes anything */
    {
        txn_moves m; meta_box *b = meta_new(); strbuf err;
        memset(&m, 0, sizeof(m)); sb_init(&err);
        CHECK(boxtxn_commit(bag, &m, b, NULL, NULL, NULL, NULL, &err) == -1);
        CHECK(err.s && strstr(err.s, "OTHER-PC") != NULL);
        meta_delete(b); sb_free(&err);
    }
    sb_free(&log);
}

/* no sign of life for long enough: the other computer crashed, and the
 * recovery is the one of a single computer */
static void foreign_stale_is_taken_over(void)
{
    const char *bag = OROOT "/stale"; char fin[1040]; strbuf log; arc_box a;
    sb_init(&log);
    crashed_edit(bag, "OTHER-PC");
    boxown_test_stale(0);
    CHECK(boxown_check(bag, NULL) == BOXOWN_FREE);
    CHECK(boxtxn_recover(bag, NULL, NULL, fin, sizeof(fin), &log) > 0);
    boxown_test_stale(-1);
    CHECK(!u8_exists(OROOT "/stale/" BOXTXN_DIR));
    CHECK(!u8_exists(OROOT "/stale/" BOXOWN_MARK));
    CHECK(valid(bag));
    CHECK(arc_load(bag, &a) == 1 && !a.in_use && !a.editing);
    sb_free(&log);
}

/* the mark of this very process, as the power cut of the tests leaves it:
 * taken over, as before there were marks */
static void own_mark_recovers(void)
{
    const char *bag = OROOT "/mine"; char fin[1040]; strbuf log;
    sb_init(&log);
    crashed_edit(bag, NULL);
    CHECK(u8_exists(OROOT "/mine/" BOXOWN_MARK));
    CHECK(boxown_check(bag, NULL) == BOXOWN_MINE);
    CHECK(boxtxn_recover(bag, NULL, NULL, fin, sizeof(fin), &log) > 0);
    CHECK(!u8_exists(OROOT "/mine/" BOXOWN_MARK));
    CHECK(valid(bag));
    sb_free(&log);
}

/* this computer, another process: dead, the mark is taken over at once;
 * alive, it holds the box until it is silent for too long */
static void same_computer_other_process(void)
{
    const char *bag = OROOT "/local"; char mark[2000], rest[400], *p, *eol; FILE *f; size_t n;
    meta_box *b; txn_moves m;
    make_bag(bag, &b, &m);
    CHECK(boxown_take(bag, NULL) == 0);
    boxown_forget(bag);
    f = u8_fopen(OROOT "/local/" BOXOWN_MARK, "rb");
    CHECK(f != NULL);
    if (!f) return;
    n = fread(mark, 1, sizeof(mark) - 400, f); mark[n] = 0;
    fclose(f);
    p = strstr(mark, "process\t");
    CHECK(p != NULL);
    if (p) {
        eol = strchr(p, '\n');
        str_copy(rest, sizeof(rest), eol ? eol : "");
        snprintf(p, 300, "process\t999999999.1%s", rest);
        put(OROOT "/local/" BOXOWN_MARK, mark);
        CHECK(boxown_check(bag, NULL) == BOXOWN_FREE);
#ifndef _WIN32
        snprintf(p, 300, "process\t%ld.1%s", (long)getppid(), rest);
        put(OROOT "/local/" BOXOWN_MARK, mark);
        CHECK(boxown_check(bag, NULL) == BOXOWN_BUSY);
        boxown_test_stale(0);
        CHECK(boxown_check(bag, NULL) == BOXOWN_FREE);
        boxown_test_stale(-1);
        snprintf(p, 300, "process\t999999999.1%s", rest);
        put(OROOT "/local/" BOXOWN_MARK, mark);
#endif
    }
    CHECK(boxown_take(bag, NULL) == 0);
    boxown_release(bag);
    CHECK(!u8_exists(OROOT "/local/" BOXOWN_MARK));
    txn_free(&m); meta_delete(b);
}

void test_boxown(void)
{
    u8_mkdir("tmp_unit");
    own_mark_comes_and_goes();
    foreign_fresh_is_left_alone();
    foreign_stale_is_taken_over();
    own_mark_recovers();
    same_computer_other_process();
}
