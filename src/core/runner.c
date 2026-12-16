#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runner.h"
#include "strbuf.h"

/* collects the bytes and calls on_line at every \n or \r */
typedef struct { strbuf line; runner_line_fn fn; void *ctx; } splitter;

static void feed(splitter *s, const char *buf, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (buf[i] == '\n' || buf[i] == '\r') {
            if (s->line.len && s->fn) s->fn(s->ctx, s->line.s);
            sb_clear(&s->line);
        } else {
            char c[2]; c[0] = buf[i]; c[1] = 0;
            sb_puts(&s->line, c);
        }
    }
}

static void flush(splitter *s)
{
    if (s->line.len && s->fn) s->fn(s->ctx, s->line.s);
    sb_clear(&s->line);
}

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>

/* copy of the running process's handle: whoever takes it with the atomic
 * exchange closes it, so runner_cancel never uses an already closed handle */
static PVOID volatile running = NULL;
static volatile LONG running_pid = 0;
static volatile LONG canceled = 0;

/* SAMdisk writes in the OEM code page, the program's internal text is UTF-8 */
typedef struct { runner_line_fn fn; void *ctx; } oem_fwd;

static void oem_to_utf8(void *c, const char *line)
{
    oem_fwd *f = (oem_fwd *)c; wchar_t *w; char *u = NULL; int nw, nu;
    nw = MultiByteToWideChar(CP_OEMCP, 0, line, -1, NULL, 0);
    w = nw > 0 ? (wchar_t *)malloc((size_t)nw * sizeof(wchar_t)) : NULL;
    if (w && MultiByteToWideChar(CP_OEMCP, 0, line, -1, w, nw) > 0) {
        nu = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
        u = nu > 0 ? (char *)malloc((size_t)nu) : NULL;
        if (u && WideCharToMultiByte(CP_UTF8, 0, w, -1, u, nu, NULL, NULL) <= 0) { free(u); u = NULL; }
    }
    f->fn(f->ctx, u ? u : line);
    free(u); free(w);
}

/* quotes an argument the way the Windows C library parses it back */
static void quote(strbuf *cmd, const char *a)
{
    const char *p; int bs = 0, k;
    if (*a && !strpbrk(a, " \t\"")) { sb_puts(cmd, a); return; }
    sb_puts(cmd, "\"");
    for (p = a; ; p++) {
        if (*p == '\\') { bs++; continue; }
        if (*p == '"' || *p == 0) {
            int n = bs * 2 + (*p == '"');
            for (k = 0; k < n; k++) sb_puts(cmd, "\\");
            bs = 0;
            if (*p == 0) break;
            sb_puts(cmd, "\"");
            continue;
        }
        for (; bs; bs--) sb_puts(cmd, "\\");
        { char c[2]; c[0] = *p; c[1] = 0; sb_puts(cmd, c); }
    }
    sb_puts(cmd, "\"");
}

/* no system error box for the programs we start: a child inherits the error
 * mode (we never pass CREATE_DEFAULT_ERROR_MODE), and with these flags the
 * loader does not stop on "a DLL is missing" waiting for a click, the
 * process exits with 0xC0000135 (128 on Windows 2000). DiscImageCreator runs
 * EccEdc and DVDAuth with system(): DVDAuth of the official package needs
 * the Visual C++ runtime, which the setup no longer installs. The mode is
 * set once and never restored: SetErrorMode is per process, and a save and
 * restore in one thread undoes another thread's */
#define CHILD_ERROR_MODE (SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX)

void runner_quiet_errors(int helper)
{
    UINT old = SetErrorMode(CHILD_ERROR_MODE);
    /* the helper also hides the crash box: a crashing EccEdc must not stop DIC */
    SetErrorMode(old | CHILD_ERROR_MODE | (helper ? SEM_NOGPFAULTERRORBOX : 0));
}

/* the program's input, inheritable: the file path (UTF-8) or NUL, also
 * when path is NULL, "" or cannot be opened */
static HANDLE open_input(const char *path)
{
    SECURITY_ATTRIBUTES sa; HANDLE h = INVALID_HANDLE_VALUE; wchar_t *w = NULL; int n;
    sa.nLength = sizeof(sa); sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    if (path && *path && (n = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0)) > 0 &&
        (w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t))) != NULL &&
        MultiByteToWideChar(CP_UTF8, 0, path, -1, w, n) > 0)
        h = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE)
        h = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    return h;
}

/* starts argv with stdin from in (NULL: NUL) and stdout/stderr on a pipe,
 * returning its read end in *rd; 0 if it does not start */
static int spawn(const char *const *argv, PROCESS_INFORMATION *pi, HANDLE *rd, HANDLE in)
{
    strbuf cmd; SECURITY_ATTRIBUTES sa; STARTUPINFOW si;
    HANDLE wr = NULL, nul; wchar_t *wcmd; int i, n, ok;

    sb_init(&cmd);
    for (i = 0; argv[i]; i++) { if (i) sb_puts(&cmd, " "); quote(&cmd, argv[i]); }
    n = MultiByteToWideChar(CP_UTF8, 0, cmd.s, -1, NULL, 0);
    wcmd = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (!wcmd) { sb_free(&cmd); return 0; }
    MultiByteToWideChar(CP_UTF8, 0, cmd.s, -1, wcmd, n);
    sb_free(&cmd);

    sa.nLength = sizeof(sa); sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    if (!CreatePipe(rd, &wr, &sa, 0)) { free(wcmd); return 0; }
    SetHandleInformation(*rd, HANDLE_FLAG_INHERIT, 0);
    nul = in ? NULL : open_input(NULL);
    if (!in && nul == INVALID_HANDLE_VALUE) {
        CloseHandle(*rd); CloseHandle(wr); free(wcmd);
        return 0;
    }

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    /* SW_HIDE: also the console that the runner_run_tty helper creates */
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = in ? in : nul; si.hStdOutput = wr; si.hStdError = wr;
    memset(pi, 0, sizeof(*pi));
    /* CREATE_NO_WINDOW: no console must flash from the GUI */
    runner_quiet_errors(0);     /* in case the program did not set it at startup */
    ok = CreateProcessW(NULL, wcmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, pi);
    free(wcmd);
    CloseHandle(wr);
    if (nul) CloseHandle(nul);
    if (!ok) { CloseHandle(*rd); return 0; }
    return 1;
}

/* oem: the output is in the OEM code page (console programs) and must be
 * converted to UTF-8; 0 if it is already UTF-8 (the runner_run_tty helper);
 * in: the program's input, NULL for NUL */
static int run_pipe(const char *const *argv, runner_line_fn on_line, void *ctx, int *exit_code, int oem,
                    HANDLE in)
{
    splitter sp; HANDLE rd = NULL;
    PROCESS_INFORMATION pi;
    DWORD got, code = 255;
    char buf[4096]; oem_fwd fw; HANDLE dup;

    if (canceled) return RUNNER_CANCELED;
    if (!spawn(argv, &pi, &rd, in)) return RUNNER_NOSTART;
    if (DuplicateHandle(GetCurrentProcess(), pi.hProcess, GetCurrentProcess(), &dup,
                        PROCESS_TERMINATE | PROCESS_QUERY_INFORMATION, FALSE, 0)) {
        InterlockedExchange(&running_pid, (LONG)pi.dwProcessId);
        InterlockedExchangePointer(&running, dup);
    }
    /* canceled while starting: runner_cancel may not have seen the handle */
    if (InterlockedCompareExchange(&canceled, 0, 0)) TerminateProcess(pi.hProcess, 1);

    fw.fn = on_line; fw.ctx = ctx;
    sb_init(&sp.line);
    if (oem) { sp.fn = on_line ? oem_to_utf8 : NULL; sp.ctx = &fw; }
    else { sp.fn = on_line; sp.ctx = ctx; }
    /* exits only when ReadFile fails (pipe closed): a 0-byte read is not the end */
    while (ReadFile(rd, buf, sizeof(buf), &got, NULL)) {
        if (got > 0) feed(&sp, buf, got);
    }
    flush(&sp);
    sb_free(&sp.line);
    CloseHandle(rd);

    WaitForSingleObject(pi.hProcess, INFINITE);
    dup = InterlockedExchangePointer(&running, NULL);
    if (dup) CloseHandle(dup);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    if (exit_code) *exit_code = (int)code;
    return canceled ? RUNNER_CANCELED : RUNNER_DONE;
}

int runner_run(const char *const *argv, runner_line_fn on_line, void *ctx, int *exit_code)
{
    return run_pipe(argv, on_line, ctx, exit_code, 1, NULL);
}

/* ---- runner_run_tty: the hidden console ----
 * SAMdisk 3.8.12 writes its progress ("Reading Cyl 3  Head 0") only to a
 * real console. The window has no console, and attaching to another
 * process's console with AttachConsole is fragile on XP: one failed attach
 * (the console is not ready yet) makes all the following ones fail,
 * forever. So there is a helper, a new process for each launch (the
 * window itself with --tty): it creates its own hidden console, runs the
 * program in it, reads its screen and passes the lines on the pipe,
 * already in UTF-8. */

#define TTY_ROWS 3000           /* buffer rows: once full, tty_shift follows the scroll */
#define TTY_COLS 160
#define TTY_NOSTART 0x4E53      /* helper exit code: the program does not start */

static char tty_helper[1024];   /* the helper: the window sets itself */

void runner_set_tty_helper(const char *exe)
{
    snprintf(tty_helper, sizeof(tty_helper), "%s", exe ? exe : "");
}

/* screen row y, without trailing spaces, in UTF-8 */
static void tty_row(HANDLE out, SHORT y, SHORT w, char *u8, size_t n)
{
    wchar_t buf[TTY_COLS + 1]; DWORD got = 0; COORD c; int k;
    c.X = 0; c.Y = y;
    if (w > TTY_COLS) w = TTY_COLS;
    if (!ReadConsoleOutputCharacterW(out, buf, (DWORD)w, c, &got)) got = 0;
    for (k = (int)got; k > 0 && (buf[k - 1] == L' ' || buf[k - 1] == 0); k--) ;
    buf[k] = 0;
    if (!WideCharToMultiByte(CP_UTF8, 0, buf, -1, u8, (int)n, NULL, NULL)) u8[0] = 0;
}

/* a progress line: "Reading Cyl 3  Head 0", "Cyl 40 Head 0" */
static int is_progress(const char *s)
{
    const char *p = strstr(s, "Cyl "), *e;
    if (p && (p == s || p[-1] == ' ') && p[4] >= '0' && p[4] <= '9') return 1;
    /* DiscImageCreator: the line ends with a count, "... (LBA) 1234/300000"
     * (spaces allowed around the slash, as optical_progress accepts) */
    e = s + strlen(s);
    while (e > s && e[-1] == ' ') e--;
    if (e == s || e[-1] < '0' || e[-1] > '9') return 0;
    while (e > s && e[-1] >= '0' && e[-1] <= '9') e--;
    while (e > s && e[-1] == ' ') e--;
    if (e == s || e[-1] != '/') return 0;
    e--;
    while (e > s && e[-1] == ' ') e--;
    return e > s && e[-1] >= '0' && e[-1] <= '9';
}

static void str_copy_row(char *dst, const char *src)
{
    size_t n = strlen(src);
    if (n > TTY_COLS * 4 - 1) n = TTY_COLS * 4 - 1;
    memcpy(dst, src, n); dst[n] = 0;
}

/* the last rows passed on, to find them again after the buffer scrolled */
#define TTY_TAIL 8

typedef struct {
    SHORT done; char status[TTY_COLS * 4];
    int ntail; char tail[TTY_TAIL][TTY_COLS * 4];
    /* the last row passed on is repeated run times at the end; anchor is
     * the row before that run. With a tail of identical rows ("Reread NG"
     * many times) any shift would match: the anchor tells the right one */
    int run, has_anchor; char anchor[TTY_COLS * 4];
} tty_state;

/* is the anchor where the rows passed on, now ending at base, put it? 1 if
 * it is not needed (the tail is not all one row) or not on screen any more */
static int tty_anchor_ok(HANDLE out, const tty_state *t, int base, SHORT w)
{
    char line[TTY_COLS * 4]; int y = base - 1 - t->run;
    if (t->run < t->ntail || !t->has_anchor || y < 0) return 1;
    tty_row(out, (SHORT)y, w, line, sizeof(line));
    return !strcmp(line, t->anchor);
}

/* the rows passed on so far end with row; keeps run and anchor up to date */
static void tty_follow(tty_state *t, const char *row, char *last)
{
    if (t->run && !strcmp(row, last)) { t->run++; return; }
    if (t->run) { strcpy(t->anchor, last); t->has_anchor = 1; }
    str_copy_row(last, row);
    t->run = 1;
}

/* rows the buffer scrolled since the last poll. It scrolls only with the
 * cursor on its last row: the rows passed on moved up by k, the smallest k
 * where the last TTY_TAIL of them are found again (-1 if they are not) */
static int tty_shift(HANDLE out, const tty_state *t, SHORT w)
{
    char line[TTY_COLS * 4]; int k, i, top = t->done - t->ntail, y;
    /* a tail of one row repeated: look for the anchor first, one row a step
     * (the tail matches almost everywhere, and the program keeps writing) */
    if (t->run >= t->ntail && t->has_anchor && (y = t->done - 1 - t->run) >= 0) {
        for (k = 0; k <= y; k++) {
            tty_row(out, (SHORT)(y - k), w, line, sizeof(line));
            if (strcmp(line, t->anchor)) continue;
            for (i = t->ntail - 1; i >= 0; i--) {
                tty_row(out, (SHORT)(top + i - k), w, line, sizeof(line));
                if (strcmp(line, t->tail[i])) break;
            }
            if (i < 0) return k;
        }
        /* the anchor scrolled away: below, the first shift beyond it */
    }
    for (k = 0; k <= top; k++) {
        for (i = t->ntail - 1; i >= 0; i--) {
            tty_row(out, (SHORT)(top + i - k), w, line, sizeof(line));
            if (strcmp(line, t->tail[i])) break;
        }
        if (i < 0 && tty_anchor_ok(out, t, t->done - k, w)) return k;
    }
    return -1;
}

/* are the rows passed on still where tty_shift found them (from = done - k)?
 * Not if the buffer scrolled again while the poll was reading */
static int tty_still(HANDLE out, const tty_state *t, int from, SHORT w)
{
    char line[TTY_COLS * 4]; int i;
    for (i = 0; i < t->ntail; i++) {
        tty_row(out, (SHORT)(from - t->ntail + i), w, line, sizeof(line));
        if (strcmp(line, t->tail[i])) return 0;
    }
    return tty_anchor_ok(out, t, from, w);
}

/* the rows above the cursor are finished: they are passed on only once.
 * The cursor row is the one SAMdisk rewrites: it is passed on only if it
 * is a progress line, otherwise a half-written line would end up twice in
 * the log. final: the program has exited, the cursor row counts too.
 * The program goes on writing while the rows are read: once the buffer is
 * full every new line moves them all up, so the rows read are kept only if
 * the last ones passed on are still in their place afterwards, otherwise
 * the poll starts again (a few times, then it keeps what it has) */
static void tty_poll(HANDLE out, tty_state *t, runner_line_fn fn, void *ctx, int final)
{
    CONSOLE_SCREEN_BUFFER_INFO bi; char line[TTY_COLS * 4], ring[TTY_TAIL][TTY_COLS * 4];
    strbuf got; int y, end, from, k, n, i, tries, check; const char *p, *q; char last[TTY_COLS * 4];
    sb_init(&got);
    for (tries = 0; tries < 20; tries++) {
        if (!GetConsoleScreenBufferInfo(out, &bi)) { sb_free(&got); return; }
        sb_clear(&got);
        end = bi.dwCursorPosition.Y + (final ? 1 : 0);
        from = t->done > bi.dwCursorPosition.Y ? bi.dwCursorPosition.Y : t->done;  /* cleared */
        check = t->ntail && from == t->done;
        /* full buffer: what was written since the last poll pushed rows out at the top */
        if (bi.dwCursorPosition.Y >= bi.dwSize.Y - 1 && check) {
            k = tty_shift(out, t, bi.dwSize.X);
            if (k < 0) check = 0;   /* scrolled past them: all on screen is new */
            from = k < 0 ? 0 : from - k;
        }
        for (y = from, n = 0; y < end; y++, n++) {
            tty_row(out, (SHORT)y, bi.dwSize.X, ring[n % TTY_TAIL], sizeof(ring[0]));
            sb_puts(&got, ring[n % TTY_TAIL]);
            sb_puts(&got, "\n");
        }
        if (!check || tty_still(out, t, from, bi.dwSize.X)) break;
    }
    /* the rows passed on: the new ones, after the last of the old ones */
    str_copy_row(last, t->ntail ? t->tail[t->ntail - 1] : "");
    for (p = got.s ? got.s : ""; (q = strchr(p, '\n')) != NULL; p = q + 1) {
        size_t len = (size_t)(q - p) < sizeof(line) - 1 ? (size_t)(q - p) : sizeof(line) - 1;
        memcpy(line, p, len); line[len] = 0;
        tty_follow(t, line, last);
        if (line[0]) fn(ctx, line);
    }
    sb_free(&got);
    if (end > from) {
        int keep = n < TTY_TAIL ? n : TTY_TAIL, old = TTY_TAIL - keep;
        char tail[TTY_TAIL][TTY_COLS * 4];
        if (old > t->ntail) old = t->ntail;
        for (i = 0; i < old; i++) strcpy(tail[i], t->tail[t->ntail - old + i]);
        for (i = 0; i < keep; i++) strcpy(tail[old + i], ring[(n - keep + i) % TTY_TAIL]);
        memcpy(t->tail, tail, sizeof(tail));
        t->ntail = old + keep;
        t->done = (SHORT)end;
    } else {
        t->done = (SHORT)from;
        if (t->ntail > from) t->ntail = from;
    }
    if (final) return;
    tty_row(out, bi.dwCursorPosition.Y, bi.dwSize.X, line, sizeof(line));
    if (is_progress(line) && strcmp(line, t->status)) {
        strcpy(t->status, line);
        fn(ctx, line);
    }
}

/* in the helper: one line towards the window */
static void to_pipe(void *c, const char *line)
{
    DWORD put;
    WriteFile((HANDLE)c, line, (DWORD)strlen(line), &put, NULL);
    WriteFile((HANDLE)c, "\n", 1, &put, NULL);
}

/* the program in the helper's console, inside a job: if the helper is
 * stopped ("Interrompi"), the job closes and stops it */
static int tty_child(const char *const *argv, HANDLE pipe, HANDLE in0, PROCESS_INFORMATION *pi, HANDLE *job)
{
    strbuf cmd; STARTUPINFOW si; wchar_t *wcmd; int i, n, ok;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; SECURITY_ATTRIBUTES sa; HANDLE in, out;
    sb_init(&cmd);
    for (i = 0; argv[i]; i++) { if (i) sb_puts(&cmd, " "); quote(&cmd, argv[i]); }
    n = MultiByteToWideChar(CP_UTF8, 0, cmd.s, -1, NULL, 0);
    wcmd = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (!wcmd) { sb_free(&cmd); return 0; }
    MultiByteToWideChar(CP_UTF8, 0, cmd.s, -1, wcmd, n);
    sb_free(&cmd);
    /* the program's input and output are the console, not the pipe the
     * helper received from the window: that one is not inherited */
    SetHandleInformation(pipe, HANDLE_FLAG_INHERIT, 0);
    sa.nLength = sizeof(sa); sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    /* input from NUL, as with runner_run: after an error DiscImageCreator
     * waits for "Press any key to continue", and with NUL it goes on. in0:
     * the helper's own input (runner_run_tty_input's file), it ends the same way */
    in = in0 ? in0 : open_input(NULL);
    out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      &sa, OPEN_EXISTING, 0, NULL);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in; si.hStdOutput = out; si.hStdError = out;
    memset(pi, 0, sizeof(*pi));
    /* out of the helper's own job, if it has one: before Windows 8 a process
     * belongs to one job only, and our job (kill on close) would be refused.
     * A job that forbids it refuses the breakaway: then without */
    ok = CreateProcessW(NULL, wcmd, NULL, NULL, TRUE, CREATE_SUSPENDED | CREATE_BREAKAWAY_FROM_JOB,
                        NULL, NULL, &si, pi);
    if (!ok) ok = CreateProcessW(NULL, wcmd, NULL, NULL, TRUE, CREATE_SUSPENDED, NULL, NULL, &si, pi);
    free(wcmd);
    if (!in0 && in != INVALID_HANDLE_VALUE) CloseHandle(in);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (!ok) return 0;
    *job = CreateJobObjectW(NULL, NULL);
    if (*job) {
        memset(&li, 0, sizeof(li));
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(*job, JobObjectExtendedLimitInformation, &li, sizeof(li));
        AssignProcessToJobObject(*job, pi->hProcess);
    }
    ResumeThread(pi->hThread);
    return 1;
}

int runner_tty_host(const char *const *argv)
{
    HANDLE pipe = GetStdHandle(STD_OUTPUT_HANDLE);  /* before the console: the pipe */
    HANDLE out, job = NULL, in = GetStdHandle(STD_INPUT_HANDLE), in0 = NULL;
    PROCESS_INFORMATION pi; DWORD code = 255, mode;
    tty_state t; COORD size; HWND w; int rc; const char *rows = getenv("RETROARCHIVER_TTY_ROWS");
    /* the input the window gave (NUL or a file) goes to the program; a
     * console handle would die with FreeConsole: then NUL */
    if (in && in != INVALID_HANDLE_VALUE && !GetConsoleMode(in, &mode))
        DuplicateHandle(GetCurrentProcess(), in, GetCurrentProcess(), &in0, 0, TRUE, DUPLICATE_SAME_ACCESS);
    runner_quiet_errors(1);     /* the program and its children inherit it */
    /* a new console of our own: if we had one (launched from a console) we leave it */
    FreeConsole();
    if (!AllocConsole()) {
        /* no console: at least the normal output, without progress */
        rc = run_pipe(argv, to_pipe, pipe, (int *)&code, 1, in0);
        return rc == RUNNER_NOSTART ? TTY_NOSTART : (int)code;
    }
    /* the helper's startup info already asks for SW_HIDE; just to be safe */
    if ((w = GetConsoleWindow()) != NULL) ShowWindow(w, SW_HIDE);
    out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      NULL, OPEN_EXISTING, 0, NULL);
    /* long rows without wrapping and enough rows not to scroll */
    /* RETROARCHIVER_TTY_ROWS: a small buffer, for the tests of the scroll */
    size.X = TTY_COLS; size.Y = rows && atoi(rows) >= 50 && atoi(rows) <= TTY_ROWS ? (SHORT)atoi(rows) : TTY_ROWS;
    if (out != INVALID_HANDLE_VALUE) SetConsoleScreenBufferSize(out, size);
    if (!tty_child(argv, pipe, in0, &pi, &job)) return TTY_NOSTART;
    memset(&t, 0, sizeof(t));
    while (WaitForSingleObject(pi.hProcess, 100) == WAIT_TIMEOUT)
        if (out != INVALID_HANDLE_VALUE) tty_poll(out, &t, to_pipe, pipe, 0);
    if (out != INVALID_HANDLE_VALUE) tty_poll(out, &t, to_pipe, pipe, 1);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    if (job) CloseHandle(job);
    return (int)code;
}

int runner_run_tty_input(const char *const *argv, const char *input,
                         runner_line_fn on_line, void *ctx, int *exit_code)
{
    const char **hv; int i, n, rc, code = 0;
    /* the helper did not read it: the file is still at its start for the fallback */
    HANDLE in = input && *input ? open_input(input) : NULL;
    hv = NULL;
    /* whoever already has a console (dskrun) or has no helper uses the pipe */
    if (tty_helper[0] && !GetConsoleWindow()) {
        for (n = 0; argv[n]; n++) ;
        hv = (const char **)malloc((size_t)(n + 3) * sizeof(*hv));
    }
    if (!hv) {
        rc = run_pipe(argv, on_line, ctx, exit_code, 1, in);
        if (in && in != INVALID_HANDLE_VALUE) CloseHandle(in);
        return rc;
    }
    hv[0] = tty_helper; hv[1] = "--tty";
    for (i = 0; i <= n; i++) hv[i + 2] = argv[i];
    rc = run_pipe(hv, on_line, ctx, &code, 0, in);
    free(hv);
    if (rc == RUNNER_NOSTART) rc = run_pipe(argv, on_line, ctx, &code, 1, in);
    else if (rc == RUNNER_DONE && code == TTY_NOSTART) rc = RUNNER_NOSTART;
    if (in && in != INVALID_HANDLE_VALUE) CloseHandle(in);
    if (rc != RUNNER_NOSTART && exit_code) *exit_code = code;
    return rc;
}

int runner_run_tty(const char *const *argv, runner_line_fn on_line, void *ctx, int *exit_code)
{
    return runner_run_tty_input(argv, NULL, on_line, ctx, exit_code);
}

/* a process's creation time, 0 if it cannot be read */
static unsigned long long created_at(HANDLE h)
{
    FILETIME c, e, k, u;
    if (!h || !GetProcessTimes(h, &c, &e, &k, &u)) return 0;
    return ((unsigned long long)c.dwHighDateTime << 32) | c.dwLowDateTime;
}

/* Terminates the processes started by pid (created at created), and theirs.
 * The helper's job should do it when the helper dies, but on Windows 7 the
 * job can be refused (seen on the PC: DiscImageCreator kept running after
 * Stop and held the drive). A parent id alone is not enough: Windows keeps
 * the id of a parent that exited long ago (Explorer's is userinit's), and
 * our helper may have been given that same id. A process created before pid
 * cannot be its child: on the host Explorer was killed that way */
static void kill_tree(unsigned long pid, unsigned long long created, int depth)
{
    PROCESSENTRY32 pe; HANDLE snap, h; unsigned long long when;
    if (depth > 4 || !created) return;
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    pe.dwSize = sizeof(pe);
    if (Process32First(snap, &pe)) {
        do {
            if (pe.th32ParentProcessID != pid || pe.th32ProcessID == pid) continue;
            h = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
            when = created_at(h);
            if (when && when >= created) {
                kill_tree(pe.th32ProcessID, when, depth + 1);
                TerminateProcess(h, 1);
            }
            if (h) CloseHandle(h);
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
}

void runner_kill_children(unsigned long pid, unsigned long long created)
{
    kill_tree(pid, created, 0);
}

void runner_cancel(void)
{
    HANDLE h;
    InterlockedExchange(&canceled, 1);      /* first the flag, then the handle */
    h = InterlockedExchangePointer(&running, NULL);
    if (h) {
        runner_kill_children((DWORD)InterlockedExchange(&running_pid, 0), created_at(h));
        TerminateProcess(h, 1);
        CloseHandle(h);
    }
}

int runner_stopped(void) { return InterlockedCompareExchange(&canceled, 0, 0) != 0; }
void runner_clear(void) { InterlockedExchange(&canceled, 0); }

/* what is in the pipe right now, without waiting for more: a child of the
 * program may keep it open even after the program has been stopped */
static void drain(HANDLE rd, char *out, size_t n, size_t *len)
{
    DWORD avail, got, room; char sink[512], *dst;
    while (PeekNamedPipe(rd, NULL, 0, NULL, &avail, NULL) && avail) {
        if (*len + 1 < n) { dst = out + *len; room = (DWORD)(n - 1 - *len); }
        else { dst = sink; room = sizeof(sink); }
        if (room > avail) room = avail;
        if (!ReadFile(rd, dst, room, &got, NULL) || !got) break;
        if (dst != sink) { *len += got; out[*len] = 0; }
    }
}

int runner_capture(const char *const *argv, char *out, size_t n, int timeout_ms, int *exit_code)
{
    PROCESS_INFORMATION pi; HANDLE rd; size_t len = 0; DWORD t0, code = 255; int rc = RUNNER_DONE;
    out[0] = 0;
    if (!spawn(argv, &pi, &rd, NULL)) return RUNNER_NOSTART;
    t0 = GetTickCount();
    for (;;) {
        drain(rd, out, n, &len);
        if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) break;
        if (GetTickCount() - t0 >= (DWORD)timeout_ms) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 2000);
            rc = RUNNER_TIMEOUT;
            break;
        }
    }
    drain(rd, out, n, &len);
    if (rc == RUNNER_DONE && GetExitCodeProcess(pi.hProcess, &code) && exit_code) *exit_code = (int)code;
    CloseHandle(rd); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return rc;
}

#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static volatile pid_t running = 0;
static volatile int canceled = 0;

/* input: the file the program reads, NULL for /dev/null */
static int run_in(const char *const *argv, const char *input, runner_line_fn on_line, void *ctx, int *exit_code)
{
    int fd[2], ok[2], st = 0; pid_t pid; splitter sp; char buf[4096], c;
    ssize_t got, r;

    if (canceled) return RUNNER_CANCELED;
    if (pipe(fd)) return RUNNER_NOSTART;
    if (pipe(ok)) { close(fd[0]); close(fd[1]); return RUNNER_NOSTART; }
    /* ok[] stays open only if exec fails: that tells whether the program exists */
    fcntl(ok[1], F_SETFD, FD_CLOEXEC);
    pid = fork();
    if (pid < 0) {
        close(fd[0]); close(fd[1]); close(ok[0]); close(ok[1]);
        return RUNNER_NOSTART;
    }
    if (pid == 0) {
        int nul = open(input && *input ? input : "/dev/null", O_RDONLY);
        if (nul < 0) nul = open("/dev/null", O_RDONLY);
        if (nul >= 0) {
            dup2(nul, 0);
            if (nul > 0) close(nul);
        }
        dup2(fd[1], 1); dup2(fd[1], 2);
        close(fd[0]); close(fd[1]); close(ok[0]);
        execvp(argv[0], (char *const *)argv);
        c = 1;
        if (write(ok[1], &c, 1) < 0) { /* nothing to do */ }
        _exit(127);
    }
    close(fd[1]); close(ok[1]);
    /* only 1 byte read means exec failed; EINTR means nothing */
    do r = read(ok[0], &c, 1); while (r < 0 && errno == EINTR);
    if (r == 1) {
        close(ok[0]); close(fd[0]);
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
        return RUNNER_NOSTART;
    }
    close(ok[0]);
    running = pid;
    if (canceled) kill(pid, SIGTERM);   /* canceled while starting */

    sb_init(&sp.line); sp.fn = on_line; sp.ctx = ctx;
    for (;;) {
        got = read(fd[0], buf, sizeof(buf));
        if (got > 0) { feed(&sp, buf, (size_t)got); continue; }
        if (got < 0 && errno == EINTR) continue;
        break;
    }
    flush(&sp);
    sb_free(&sp.line);
    close(fd[0]);
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
    running = 0;
    if (exit_code) *exit_code = WIFEXITED(st) ? WEXITSTATUS(st) : 255;
    return canceled ? RUNNER_CANCELED : RUNNER_DONE;
}

void runner_set_tty_helper(const char *exe) { (void)exe; }
void runner_quiet_errors(int helper) { (void)helper; }

int runner_run(const char *const *argv, runner_line_fn on_line, void *ctx, int *exit_code)
{
    return run_in(argv, NULL, on_line, ctx, exit_code);
}

int runner_run_tty_input(const char *const *argv, const char *input,
                         runner_line_fn on_line, void *ctx, int *exit_code)
{
    return run_in(argv, input, on_line, ctx, exit_code);
}

int runner_run_tty(const char *const *argv, runner_line_fn on_line, void *ctx, int *exit_code)
{
    return run_in(argv, NULL, on_line, ctx, exit_code);
}

void runner_cancel(void)
{
    pid_t p = running;
    canceled = 1;
    if (p > 0) kill(p, SIGTERM);
}

int runner_stopped(void) { return canceled != 0; }
void runner_clear(void) { canceled = 0; }

static long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

/* waits at most wait ms for something to arrive and takes it; 0 at end of pipe */
static int take(int fd, int wait, char *out, size_t n, size_t *len)
{
    struct pollfd p; char sink[512]; ssize_t got;
    p.fd = fd; p.events = POLLIN; p.revents = 0;
    if (poll(&p, 1, wait) <= 0) return 1;
    if (*len + 1 < n) got = read(fd, out + *len, n - 1 - *len);
    else got = read(fd, sink, sizeof(sink));
    if (got == 0) return 0;
    if (got > 0 && *len + 1 < n) { *len += (size_t)got; out[*len] = 0; }
    return 1;
}

int runner_capture(const char *const *argv, char *out, size_t n, int timeout_ms, int *exit_code)
{
    int fd[2], ok[2], st = 0, open_pipe = 1, rc = RUNNER_DONE; pid_t pid; ssize_t r; char c;
    size_t len = 0; long t0;

    out[0] = 0;
    if (pipe(fd)) return RUNNER_NOSTART;
    if (pipe(ok)) { close(fd[0]); close(fd[1]); return RUNNER_NOSTART; }
    fcntl(ok[1], F_SETFD, FD_CLOEXEC);
    pid = fork();
    if (pid < 0) {
        close(fd[0]); close(fd[1]); close(ok[0]); close(ok[1]);
        return RUNNER_NOSTART;
    }
    if (pid == 0) {
        int nul = open("/dev/null", O_RDONLY);
        setpgid(0, 0);                  /* stopped together with its children */
        if (nul >= 0) { dup2(nul, 0); if (nul > 0) close(nul); }
        dup2(fd[1], 1); dup2(fd[1], 2);
        close(fd[0]); close(fd[1]); close(ok[0]);
        execvp(argv[0], (char *const *)argv);
        c = 1;
        if (write(ok[1], &c, 1) < 0) { /* nothing to do */ }
        _exit(127);
    }
    close(fd[1]); close(ok[1]);
    do r = read(ok[0], &c, 1); while (r < 0 && errno == EINTR);
    close(ok[0]);
    if (r == 1) {
        close(fd[0]);
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
        return RUNNER_NOSTART;
    }
    t0 = now_ms();
    for (;;) {
        if (open_pipe) open_pipe = take(fd[0], 50, out, n, &len);
        else poll(NULL, 0, 50);
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        if (now_ms() - t0 >= timeout_ms) {
            kill(-pid, SIGKILL); kill(pid, SIGKILL);
            while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
            rc = RUNNER_TIMEOUT;
            break;
        }
    }
    while (open_pipe && take(fd[0], 0, out, n, &len)) {
        struct pollfd p; p.fd = fd[0]; p.events = POLLIN; p.revents = 0;
        if (poll(&p, 1, 0) <= 0) break;     /* nothing else right now */
    }
    close(fd[0]);
    if (rc == RUNNER_DONE && exit_code) *exit_code = WIFEXITED(st) ? WEXITSTATUS(st) : 255;
    return rc;
}
#endif
