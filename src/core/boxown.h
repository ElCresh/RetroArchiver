/* boxown - who is working on a box. The archive may sit on a network share
 * opened by two computers: while one reads, edits, converts or uploads a
 * box, the other must not recover, resume or change it. The one at work
 * leaves a mark in the box's folder (BOXOWN_MARK: a tag file outside the
 * manifests, never uploaded, removed when the work ends) with its computer
 * name, its process and when it started, and writes it again every
 * BOXOWN_BEAT_S seconds: the file's modification time is its sign of life.
 *
 * A mark of another process counts while it is fresh. Stale (no sign of
 * life for BOXOWN_STALE_S: the owner crashed or lost the network), or of a
 * process of this computer that no longer runs, it is taken over: that is
 * the recovery after a power cut. Fresh is measured on the file server's
 * clock, the mark's time against that of a file written now in the same
 * folder: the clocks of two computers may differ. */
#ifndef BOXOWN_H
#define BOXOWN_H
#include <stddef.h>
#include "strbuf.h"

#define BOXOWN_MARK    ".in-use"
#define BOXOWN_BEAT_S  60
#define BOXOWN_STALE_S 600

enum { BOXOWN_FREE, BOXOWN_MINE, BOXOWN_BUSY };

typedef struct {
    char computer[64];          /* who holds the box */
    char since[20];             /* when it took it, its own local time */
} boxown_info;

/* BOXOWN_FREE no mark, or one that can be taken over; _MINE this process's;
 * _BUSY another's, fresh: who says whose (may be NULL) */
int  boxown_check(const char *bagdir, boxown_info *who);
/* 0: the box is this process's (taken now, or once more: every take wants
 * its release); -1 it is in use, with who */
int  boxown_take(const char *bagdir, boxown_info *who);
/* the last release removes the mark */
void boxown_release(const char *bagdir);
/* the box's folder was renamed while held */
void boxown_moved(const char *from, const char *to);
/* M_BOX_IN_USE for who */
void boxown_busy_text(strbuf *out, const boxown_info *who);
/* take, and on -1 the text in err */
int  boxown_take_err(const char *bagdir, strbuf *err);

/* tests only: forgets a held box without removing its mark, as if the
 * process had died there */
void boxown_forget(const char *bagdir);
/* tests only: pretend to be another computer (NULL: back to this one), and
 * the seconds after which a mark is stale (negative: BOXOWN_STALE_S) */
void boxown_test_computer(const char *name);
void boxown_test_stale(int seconds);

#endif
