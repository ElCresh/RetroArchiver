#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "boxown.h"
#include "fsu8.h"
#include "messages.h"
#include "meta.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#endif

#define CP(dst, src) str_copy(dst, sizeof(dst), src)
#define MARK_ID "retroarchiver-owner 1"
#define MAXHELD 16

typedef struct { char dir[1040]; int count; time_t beat; } held_box;

static held_box g_held[MAXHELD];
static char g_test_computer[64];
static int  g_test_stale = -1;

void boxown_test_computer(const char *name) { CP(g_test_computer, name ? name : ""); }
void boxown_test_stale(int seconds) { g_test_stale = seconds; }

/* ---- the list of held boxes: the window takes them in several threads ---- */

#ifdef _WIN32
static CRITICAL_SECTION g_cs;
static LONG g_cs_state;         /* 0 none, 1 being made, 2 ready */
static LONG g_thread;

static void lock(void)
{
    if (InterlockedCompareExchange(&g_cs_state, 1, 0) == 0) {
        InitializeCriticalSection(&g_cs);
        InterlockedExchange(&g_cs_state, 2);
    }
    while (g_cs_state != 2) Sleep(1);
    EnterCriticalSection(&g_cs);
}
static void unlock(void) { LeaveCriticalSection(&g_cs); }
#else
static void lock(void) {}
static void unlock(void) {}
#endif

static held_box *held_find(const char *dir)
{
    int i;
    for (i = 0; i < MAXHELD; i++) if (g_held[i].count && !strcmp(g_held[i].dir, dir)) return &g_held[i];
    return NULL;
}

static held_box *held_add(const char *dir)
{
    int i;
    for (i = 0; i < MAXHELD; i++)
        if (!g_held[i].count) {
            CP(g_held[i].dir, dir);
            g_held[i].count = 1;
            g_held[i].beat = time(NULL);
            return &g_held[i];
        }
    return NULL;
}

/* ---- who this process is ---- */

static void this_computer(char *out, size_t n)
{
    if (g_test_computer[0]) { str_copy(out, n, g_test_computer); return; }
#ifdef _WIN32
    {
        wchar_t w[MAX_COMPUTERNAME_LENGTH + 1]; DWORD k = MAX_COMPUTERNAME_LENGTH + 1;
        out[0] = 0;
        if (GetComputerNameW(w, &k)) WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)n, NULL, NULL);
    }
#else
    if (gethostname(out, n)) out[0] = 0;
    out[n - 1] = 0;
#endif
    if (!out[0]) str_copy(out, n, "unknown");
}

#ifdef _WIN32
/* when a process started: with its number it names one process for good */
static unsigned long long started(HANDLE h)
{
    FILETIME c, e, k, u;
    if (!GetProcessTimes(h, &c, &e, &k, &u)) return 0;
    return ((unsigned long long)c.dwHighDateTime << 32) | c.dwLowDateTime;
}
#endif

/* "number.start": the number alone is used again after a restart */
static void this_process(char *out, size_t n)
{
#ifdef _WIN32
    snprintf(out, n, "%lu.%llu", (unsigned long)GetCurrentProcessId(), started(GetCurrentProcess()));
#else
    static long at;
    if (!at) at = (long)time(NULL);
    snprintf(out, n, "%ld.%ld", (long)getpid(), at);
#endif
    if (g_test_computer[0]) str_copy(out, n, "1.1");
}

/* a process of this computer, from its mark: does it still run? */
static int process_alive(const char *token)
{
    unsigned long pid = strtoul(token, NULL, 10);
#ifdef _WIN32
    const char *dot = strchr(token, '.');
    unsigned long long want = dot ? strtoull(dot + 1, NULL, 10) : 0, got; DWORD code = 0;
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, (DWORD)pid);
    int alive;
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED;   /* there, but someone else's */
    got = started(h);
    alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE && (!want || !got || want == got);
    CloseHandle(h);
    return alive;
#else
    if (!pid) return 0;
    return kill((pid_t)pid, 0) == 0 || errno == EPERM;
#endif
}

/* ---- the mark ---- */

typedef struct { char computer[64], process[48], since[20]; } mark;

static void mark_path(const char *bagdir, char *out, size_t n) { u8_join(out, n, bagdir, BOXOWN_MARK); }

/* 0 read (a mark being written may come back empty: computer "") */
static int mark_read(const char *bagdir, mark *m)
{
    char p[1100], line[200], *tab, *e; FILE *f;
    memset(m, 0, sizeof(*m));
    mark_path(bagdir, p, sizeof(p));
    if (!(f = u8_fopen(p, "rb"))) return -1;
    while (fgets(line, sizeof(line), f)) {
        e = line + strlen(line);
        while (e > line && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
        if (!(tab = strchr(line, '\t'))) continue;
        *tab++ = 0;
        if (!strcmp(line, "computer")) CP(m->computer, tab);
        else if (!strcmp(line, "process")) CP(m->process, tab);
        else if (!strcmp(line, "since")) CP(m->since, tab);
    }
    fclose(f);
    return 0;
}

/* written again as it is for the sign of life: the same bytes, never an
 * empty file in between for who reads it meanwhile */
static int mark_write(const char *bagdir, const mark *m, int again)
{
    char p[1100]; FILE *f; int ok;
    mark_path(bagdir, p, sizeof(p));
    if (!(f = u8_fopen(p, again ? "r+b" : "wb"))) return -1;
    ok = fprintf(f, MARK_ID "\ncomputer\t%s\nprocess\t%s\nsince\t%s\n", m->computer, m->process, m->since) > 0;
    if (fclose(f)) ok = 0;
    return ok ? 0 : -1;
}

static void mark_mine(mark *m)
{
    memset(m, 0, sizeof(*m));
    this_computer(m->computer, sizeof(m->computer));
    this_process(m->process, sizeof(m->process));
    meta_now(m->since);
}

/* seconds since the mark's last sign of life, on the clock of the disk that
 * holds it: a file written now next to it says what time it is there */
static long long mark_age(const char *bagdir)
{
    char p[1100], probe[1200], me[48]; long long at, now = -1; FILE *f;
    mark_path(bagdir, p, sizeof(p));
    if ((at = u8_mtime(p)) < 0) return 0;
    this_process(me, sizeof(me));
    snprintf(probe, sizeof(probe), "%s.%s.clock", p, me);
    if ((f = u8_fopen(probe, "wb")) != NULL) {
        fputs("clock\n", f);
        fclose(f);
        now = u8_mtime(probe);
        u8_remove(probe);
    }
    if (now < 0) now = (long long)time(NULL);       /* a folder that cannot be written */
    return now - at;
}

static int stale_after(void) { return g_test_stale >= 0 ? g_test_stale : BOXOWN_STALE_S; }

static int check(const char *bagdir, boxown_info *who)
{
    mark m, me; int fresh;
    if (who) memset(who, 0, sizeof(*who));
    if (mark_read(bagdir, &m)) return BOXOWN_FREE;
    mark_mine(&me);
    if (!strcmp(m.computer, me.computer) && !strcmp(m.process, me.process)) return BOXOWN_MINE;
    fresh = mark_age(bagdir) < stale_after();
    if (!strcmp(m.computer, me.computer) && !process_alive(m.process)) fresh = 0;
    if (!fresh) return BOXOWN_FREE;
    if (who) {
        CP(who->computer, m.computer[0] ? m.computer : "?");
        CP(who->since, m.since);
    }
    return BOXOWN_BUSY;
}

int boxown_check(const char *bagdir, boxown_info *who) { return check(bagdir, who); }

/* ---- the sign of life: a thread on Windows; elsewhere (the tests) the
 * mark is as old as its take ---- */

#ifdef _WIN32
static DWORD WINAPI beat_thread(LPVOID p)
{
    (void)p;
    for (;;) {
        int i; time_t now;
        Sleep(5000);
        lock();
        now = time(NULL);
        for (i = 0; i < MAXHELD; i++) {
            mark m;
            if (!g_held[i].count || now - g_held[i].beat < BOXOWN_BEAT_S) continue;
            g_held[i].beat = now;
            /* only while it is still ours: taken over, it is left alone */
            if (mark_read(g_held[i].dir, &m) == 0 && check(g_held[i].dir, NULL) == BOXOWN_MINE)
                mark_write(g_held[i].dir, &m, 1);
        }
        unlock();
    }
    return 0;
}

static void beat_start(void)
{
    HANDLE th;
    if (InterlockedCompareExchange(&g_thread, 1, 0) != 0) return;
    th = CreateThread(NULL, 0, beat_thread, NULL, 0, NULL);
    if (th) CloseHandle(th);
    else InterlockedExchange(&g_thread, 0);
}
#else
static void beat_start(void) {}
#endif

/* ---- taking and leaving ---- */

static int take(const char *bagdir, boxown_info *who)
{
    held_box *h = held_find(bagdir); mark m, back; int st;
    if (h) { h->count++; return 0; }
    if ((st = check(bagdir, who)) == BOXOWN_BUSY) return -1;
    mark_mine(&m);
    /* a folder that cannot be written (or is not there yet) holds no mark:
     * the work that follows will say what is wrong with it */
    if (mark_write(bagdir, &m, 0) == 0) {
        /* two computers at the same moment: the last one to write stays */
        if (mark_read(bagdir, &back) == 0 && back.process[0] &&
            (strcmp(back.computer, m.computer) || strcmp(back.process, m.process))) {
            if (who) { CP(who->computer, back.computer); CP(who->since, back.since); }
            return -1;
        }
        held_add(bagdir);
        beat_start();
    }
    return 0;
}

int boxown_take(const char *bagdir, boxown_info *who)
{
    int rc;
    lock();
    rc = take(bagdir, who);
    unlock();
    return rc;
}

void boxown_release(const char *bagdir)
{
    held_box *h; char p[1100];
    lock();
    if ((h = held_find(bagdir)) != NULL && --h->count == 0) {
        mark_path(bagdir, p, sizeof(p));
        u8_remove(p);
    }
    unlock();
}

void boxown_forget(const char *bagdir)
{
    held_box *h;
    lock();
    if ((h = held_find(bagdir)) != NULL) h->count = 0;
    unlock();
}

void boxown_moved(const char *from, const char *to)
{
    held_box *h;
    lock();
    if ((h = held_find(from)) != NULL) CP(h->dir, to);
    unlock();
}

void boxown_busy_text(strbuf *out, const boxown_info *who)
{
    sb_printf(out, M_BOX_IN_USE, who->computer, who->since[0] ? who->since : "?", BOXOWN_STALE_S / 60);
}

int boxown_take_err(const char *bagdir, strbuf *err)
{
    boxown_info who;
    if (boxown_take(bagdir, &who) == 0) return 0;
    if (err) boxown_busy_text(err, &who);
    return -1;
}
