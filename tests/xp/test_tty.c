/* test_tty - runner_run_tty on Windows, from a process without a console
 * like the window: the fake SAMdisk writes progress ("Cyl 20 Head 0")
 * only on a console, like the real SAMdisk 3.8.12, and here it must arrive.
 * With runner_run (the pipe) it must not.
 *
 *   tty_test.exe FAKE_SAMDISK FIXTURES [SAMDISK IMAGE.dsk]
 *   (make test runs it from build/; on the VM also with the real SAMdisk) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "core/runner.h"

static int fails;

static void ok(const char *what, int cond)
{
    printf("  %s   %s\n", cond ? "ok" : "NO", what);
    if (!cond) fails++;
}

typedef struct { int cyl, done, lines; char last_cyl[64]; char first[4][160]; } seen;

/* the first lines received, to show when a check fails */
static void show(const seen *s, const char *what, int rc, int code)
{
    int i;
    printf("       %s: rc %d, code %d, %d lines\n", what, rc, code, s->lines);
    for (i = 0; i < 4 && i < s->lines; i++) printf("       [%s]\n", s->first[i]);
}

static void on_line(void *c, const char *line)
{
    seen *s = (seen *)c;
    if (s->lines < 4) snprintf(s->first[s->lines], sizeof(s->first[0]), "%s", line);
    s->lines++;
    /* "Cyl 20 Head 0" from the fake, "Reading Cyl 3  Head 0" from the real SAMdisk */
    if (!strncmp(line, "Cyl ", 4) || !strncmp(line, "Reading Cyl ", 12)) {
        /* the same progress line must not arrive twice in a row */
        if (strcmp(line, s->last_cyl)) s->cyl++;
        snprintf(s->last_cyl, sizeof(s->last_cyl), "%s", line);
    }
    if (strstr(line, "fake_samdisk: copied")) s->done++;
}

/* Stop while a program runs in the hidden console: the program must die too.
 * The test first enters a job that forbids breaking away, like the processes
 * that Windows 7 starts from Explorer: there the helper's own job was refused
 * and DiscImageCreator survived Stop, holding the drive */
typedef struct { const char *self; DWORD pid; int rc; } stopper;

static void on_pid(void *c, const char *line)
{
    stopper *s = (stopper *)c;
    if (!strncmp(line, "pid ", 4)) s->pid = (DWORD)strtoul(line + 4, NULL, 10);
}

static DWORD WINAPI stop_thread(LPVOID p)
{
    stopper *s = (stopper *)p; const char *cmd[3]; int code;
    cmd[0] = s->self; cmd[1] = "--sleep"; cmd[2] = NULL;
    s->rc = runner_run_tty(cmd, on_pid, s, &code);
    return 0;
}

static void test_stop(const char *self)
{
    HANDLE job = CreateJobObjectW(NULL, NULL), th, child; stopper s; int i, dead;
    if (job) AssignProcessToJobObject(job, GetCurrentProcess());
    memset(&s, 0, sizeof(s));
    s.self = self;
    th = CreateThread(NULL, 0, stop_thread, &s, 0, NULL);
    for (i = 0; i < 100 && !s.pid; i++) Sleep(100);
    ok("stop: the program in the console has started", s.pid != 0);
    runner_cancel();
    WaitForSingleObject(th, 10000);
    CloseHandle(th);
    child = s.pid ? OpenProcess(SYNCHRONIZE, FALSE, s.pid) : NULL;
    dead = !child || WaitForSingleObject(child, 5000) == WAIT_OBJECT_0;
    if (child) { if (!dead) TerminateProcess(child, 1); CloseHandle(child); }
    ok("stop: the program dies with the helper, also inside a job", dead);
    runner_clear();
}

/* a program whose DLL is missing (nodll.exe, next to this one): the
 * loader's box would wait for a click, so it runs in a thread with a limit */
typedef struct { const char *exe; int tty, rc, code, lines; } nodll_run;

static void count_line(void *c, const char *line) { (void)line; ((nodll_run *)c)->lines++; }

static DWORD WINAPI nodll_thread(LPVOID p)
{
    nodll_run *r = (nodll_run *)p; const char *cmd[2];
    cmd[0] = r->exe; cmd[1] = NULL;
    r->rc = r->tty ? runner_run_tty(cmd, count_line, r, &r->code) : runner_run(cmd, count_line, r, &r->code);
    return 0;
}

static void test_nodll(const char *self)
{
    char exe[MAX_PATH], *slash; nodll_run r; HANDLE th; int k, done;
    snprintf(exe, sizeof(exe), "%s", self);
    if ((slash = strrchr(exe, '\\')) != NULL) slash[1] = 0; else exe[0] = 0;
    strncat(exe, "nodll.exe", sizeof(exe) - strlen(exe) - 1);
    if (GetFileAttributesA(exe) == INVALID_FILE_ATTRIBUTES) {
        printf("  --   nodll.exe not next to tty_test.exe: missing-DLL check skipped\n");
        return;
    }
    /* a program that did not call runner_quiet_errors at startup: the
     * runner sets the mode itself before starting the child */
    SetErrorMode(0);
    for (k = 0; k < 2; k++) {
        memset(&r, 0, sizeof(r));
        r.exe = exe; r.tty = k; r.code = -1;
        th = CreateThread(NULL, 0, nodll_thread, &r, 0, NULL);
        done = WaitForSingleObject(th, 20000) == WAIT_OBJECT_0;
        if (!done) { runner_cancel(); WaitForSingleObject(th, 10000); runner_clear(); }
        CloseHandle(th);
        printf("       %s: rc %d, code 0x%08lX, %d lines\n", k ? "console" : "pipe", r.rc,
               (unsigned long)(DWORD)r.code, r.lines);
        /* 0xC0000135 from XP on; Windows 2000's loader exits with 128
         * (seen on the w2k VM, 2026-12-16) */
        ok(k ? "console: a missing DLL ends the program without a box (0xC0000135, 128 on 2000)"
             : "pipe: a missing DLL ends the program without a box (0xC0000135, 128 on 2000)",
           done && r.rc == RUNNER_DONE && ((DWORD)r.code == 0xC0000135UL || r.code == 128));
    }
    ok("the error mode stays set, never restored (no race between threads)",
       (SetErrorMode(0) & SEM_FAILCRITICALERRORS) != 0);
    runner_quiet_errors(0);
}

/* the same row many times ("Reread NG"): a tail of identical rows matches
 * any shift, the row before the run tells the right one */
typedef struct { int same, next, bad; } repeated;

static void on_repeated(void *c, const char *line)
{
    repeated *r = (repeated *)c; int v;
    if (!strcmp(line, "same")) { r->same++; return; }
    if (strncmp(line, "line ", 5)) return;
    v = atoi(line + 5);
    if (v == r->next) r->next++; else r->bad++;
}

static void test_repeated(const char *self)
{
    const char *cmd[3]; repeated r; int code = -1, rc;
    cmd[0] = self; cmd[1] = "--repeat"; cmd[2] = NULL;
    SetEnvironmentVariableA("RETROARCHIVER_TTY_ROWS", "300");
    memset(&r, 0, sizeof(r));
    rc = runner_run_tty(cmd, on_repeated, &r, &code);
    SetEnvironmentVariableA("RETROARCHIVER_TTY_ROWS", NULL);
    printf("       8 x (50 numbered + 100 identical), 300 rows: %d numbered in order, %d out of place, "
           "%d identical\n", r.next, r.bad, r.same);
    ok("console: runs of identical lines through a full buffer, none lost",
       rc == RUNNER_DONE && code == 0 && r.next == 400 && r.bad == 0 && r.same == 800);
}

/* more lines than the hidden console's buffer has rows: the rows that
 * scroll away at the top must arrive all the same, once and in order */
typedef struct { int next, bad; } numbered;

static void on_numbered(void *c, const char *line)
{
    numbered *n = (numbered *)c; int v;
    if (strncmp(line, "line ", 5)) return;
    v = atoi(line + 5);
    if (v == n->next) n->next++; else n->bad++;
}

static void test_scroll(const char *self, const char *rows, int lines)
{
    const char *cmd[4]; char count[16], what[120]; numbered n; int code = -1, rc;
    snprintf(count, sizeof(count), "%d", lines);
    cmd[0] = self; cmd[1] = "--lines"; cmd[2] = count; cmd[3] = NULL;
    SetEnvironmentVariableA("RETROARCHIVER_TTY_ROWS", rows);
    memset(&n, 0, sizeof(n));
    rc = runner_run_tty(cmd, on_numbered, &n, &code);
    SetEnvironmentVariableA("RETROARCHIVER_TTY_ROWS", NULL);
    printf("       %d lines, buffer of %s rows: %d in order, %d out of place\n", lines,
           rows ? rows : "3000", n.next, n.bad);
    snprintf(what, sizeof(what), "console: %d lines through %s rows, all of them, once, in order",
             lines, rows ? rows : "3000");
    ok(what, rc == RUNNER_DONE && code == 0 && n.next == lines && n.bad == 0);
}

/* Stop kills the children of the running program, found by parent id: a
 * process created before that parent is not its child even if its parent
 * id says so (Windows reuses the id of a parent that exited: on the host
 * Explorer, whose parent userinit.exe is long gone, was killed that way).
 * Here: a sleeper started by this test survives when the "parent" looks
 * created after it, and dies with this test's real creation time */
static unsigned long long when_created(HANDLE h)
{
    FILETIME c, e, k, u;
    if (!GetProcessTimes(h, &c, &e, &k, &u)) return 0;
    return ((unsigned long long)c.dwHighDateTime << 32) | c.dwLowDateTime;
}

static void test_kill_children(const char *self)
{
    char cmd[MAX_PATH + 16]; STARTUPINFOA si; PROCESS_INFORMATION pi; int alive;
    memset(&si, 0, sizeof(si)); si.cb = sizeof(si);
    snprintf(cmd, sizeof(cmd), "\"%s\" --sleep", self);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        ok("kill children: the sleeper starts", 0);
        return;
    }
    /* a parent "created" one second after the sleeper: the sleeper is older */
    runner_kill_children(GetCurrentProcessId(), when_created(pi.hProcess) + 10000000ULL);
    alive = WaitForSingleObject(pi.hProcess, 1000) == WAIT_TIMEOUT;
    ok("kill children: a process older than the parent is left alone", alive);
    runner_kill_children(GetCurrentProcessId(), when_created(GetCurrentProcess()));
    ok("kill children: the parent's real child is killed", WaitForSingleObject(pi.hProcess, 5000) == WAIT_OBJECT_0);
    TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
}

int main(int argc, char **argv)
{
    const char *cmd[5]; seen s; int code = -1, rc; FILE *f;
    char out[MAX_PATH], script[MAX_PATH + 16], pos[MAX_PATH + 32], self[MAX_PATH];
    /* like the window: launched with --tty it acts as an intermediary */
    if (argc >= 3 && !strcmp(argv[1], "--tty")) return runner_tty_host((const char *const *)argv + 2);
    /* a program that runs until stopped, for test_stop */
    if (argc >= 2 && !strcmp(argv[1], "--sleep")) {
        printf("pid %lu\n", (unsigned long)GetCurrentProcessId());
        fflush(stdout);
        Sleep(60000);
        return 0;
    }
    /* numbered lines, paced so that the reader keeps up with a small buffer */
    if (argc >= 3 && !strcmp(argv[1], "--lines")) {
        int i, n = atoi(argv[2]);
        for (i = 0; i < n; i++) {
            printf("line %05d\n", i);
            if (i % 40 == 39) { fflush(stdout); Sleep(30); }
        }
        return 0;
    }
    /* 8 blocks of 50 numbered lines and 100 identical ones, paced: a run
     * stays shorter than the test buffer, or its anchor would scroll away */
    if (argc >= 2 && !strcmp(argv[1], "--repeat")) {
        int b, i, k = 0;
        for (b = 0; b < 8; b++)
            for (i = 0; i < 150; i++) {
                if (i < 50) printf("line %05d\n", b * 50 + i); else printf("same\n");
                if (++k % 40 == 0) { fflush(stdout); Sleep(30); }
            }
        return 0;
    }
    if (argc < 3) { printf("usage: tty_test.exe FAKE_SAMDISK FIXTURES\n"); return 2; }
    GetModuleFileNameA(NULL, self, sizeof(self));
    runner_set_tty_helper(self);
    /* like the window: no console. Launched from make, the output stays
     * on the pipe and the exit code arrives */
    FreeConsole();
    SetEnvironmentVariableA("FAKE_SAMDISK_DIR", argv[2]);
    GetTempPathA(sizeof(out), out);
    snprintf(script, sizeof(script), "%stty_test.txt", out);
    snprintf(pos, sizeof(pos), "%s.pos", script);
    if (!(f = fopen(script, "w"))) { printf("cannot write %s\n", script); return 2; }
    fputs("ident_a\nident_a\n", f);         /* one copy with the console, one with the pipe */
    fclose(f);
    DeleteFileA(pos);
    SetEnvironmentVariableA("FAKE_SAMDISK_SCRIPT", script);
    strncat(out, "tty_test.dsk", sizeof(out) - strlen(out) - 1);
    cmd[0] = argv[1]; cmd[1] = "copy"; cmd[2] = "a:"; cmd[3] = out; cmd[4] = NULL;

    printf("\nrunner_run_tty\n");
    ok("the process has no console (like the window)", GetConsoleWindow() == NULL);
    memset(&s, 0, sizeof(s));
    rc = runner_run_tty(cmd, on_line, &s, &code);
    if (rc != RUNNER_DONE || code || s.cyl < 2) show(&s, "console", rc, code);
    ok("console: the program exits with 0", rc == RUNNER_DONE && code == 0);
    ok("console: progress lines arrive", s.cyl >= 2);
    ok("console: the final line arrives only once", s.done == 1);
    ok("console: no console left attached", GetConsoleWindow() == NULL);

    memset(&s, 0, sizeof(s));
    rc = runner_run(cmd, on_line, &s, &code);
    if (rc != RUNNER_DONE || s.done != 1) show(&s, "pipe", rc, code);
    ok("pipe: no progress, like the real SAMdisk", rc == RUNNER_DONE && s.cyl == 0 && s.done == 1);

    cmd[0] = "non_esiste_davvero.exe";
    rc = runner_run_tty(cmd, on_line, &s, &code);
    ok("console: missing program = RUNNER_NOSTART", rc == RUNNER_NOSTART);

    /* the answer to a question (DiscImageCreator's drive offset) from a
     * file, through the hidden console */
    {
        const char *ask[] = { "cmd.exe", "/c", "set /p X=& call echo got [%X%]", NULL };
        char in[MAX_PATH + 16];
        GetTempPathA(MAX_PATH, in);
        strncat(in, "tty_input.txt", sizeof(in) - strlen(in) - 1);
        if ((f = fopen(in, "wb")) != NULL) { fputs("+6\r\n", f); fclose(f); }
        memset(&s, 0, sizeof(s));
        rc = runner_run_tty_input(ask, in, on_line, &s, &code);
        if (rc != RUNNER_DONE || s.lines < 1 || strcmp(s.first[0], "got [+6]")) show(&s, "input", rc, code);
        ok("console: the program reads its answer from the file", rc == RUNNER_DONE && s.lines >= 1 &&
           !strcmp(s.first[0], "got [+6]"));
        memset(&s, 0, sizeof(s));
        rc = runner_run_tty(ask, on_line, &s, &code);
        ok("console: without a file the input is NUL", rc == RUNNER_DONE && s.lines >= 1 &&
           !strncmp(s.first[0], "got [", 5) && !strstr(s.first[0], "+6"));
        DeleteFileA(in);
    }

    /* on the VM: the real SAMdisk (argument 3) with "scan SOURCE" (argument 4),
     * which surely writes, and with "copy SOURCE" (on a: it writes "Cyl") */
    if (argc >= 5) {
        const char *sc[4];
        sc[0] = argv[3]; sc[1] = "scan"; sc[2] = argv[4]; sc[3] = NULL;
        memset(&s, 0, sizeof(s));
        rc = runner_run_tty(sc, on_line, &s, &code);
        show(&s, "real SAMdisk, scan", rc, code);
        ok("real SAMdisk: with the console the scan output arrives", rc == RUNNER_DONE && s.lines > 0);
        cmd[0] = argv[3]; cmd[2] = argv[4];
        memset(&s, 0, sizeof(s));
        rc = runner_run_tty(cmd, on_line, &s, &code);
        show(&s, "real SAMdisk", rc, code);
        printf("       real SAMdisk: code %d, %d lines, %d progress (last: %s)\n",
               code, s.lines, s.cyl, s.last_cyl);
        ok("real SAMdisk: with the console progress arrives", rc == RUNNER_DONE && code == 0 && s.cyl >= 2);
    }

    test_nodll(self);
    test_kill_children(self);
    test_scroll(self, "300", 4000);
    test_scroll(self, NULL, 3500);
    test_repeated(self);

    /* last: it leaves the test inside a job */
    test_stop(self);

    DeleteFileA(out); DeleteFileA(script); DeleteFileA(pos);
    printf("\ntty: %d failed\n", fails);
    return fails ? 1 : 0;
}
