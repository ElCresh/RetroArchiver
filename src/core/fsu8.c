#include <stdlib.h>
#include <string.h>
#include "fsu8.h"

static int u8_rmdir(const char *path);

typedef struct {
    const char *root; char rel[1024];
    void (*fn)(void *, const char *); void *ctx;
} walker;

static void walk_one(void *c, const char *name, int isdir)
{
    walker *w = (walker *)c; char full[1024];
    size_t len = strlen(w->rel), k = strlen(name);
    if (len + k + 2 > sizeof(w->rel)) return;      /* path too long: it is not there */
    if (len) w->rel[len] = '/';
    memcpy(w->rel + len + (len ? 1 : 0), name, k + 1);
    if (isdir) {
        u8_join(full, sizeof(full), w->root, w->rel);
        u8_listdir(full, walk_one, w);
    } else {
        w->fn(w->ctx, w->rel);
    }
    w->rel[len] = 0;
}

int u8_walk(const char *dir, void (*fn)(void *ctx, const char *rel), void *ctx)
{
    walker w;
    w.root = dir; w.rel[0] = 0; w.fn = fn; w.ctx = ctx;
    return u8_listdir(dir, walk_one, &w);
}

typedef struct { const char *dir; int bad; } rm_ctx;

static void rm_one(void *c, const char *name, int isdir)
{
    rm_ctx *r = (rm_ctx *)c; char full[1024];
    u8_join(full, sizeof(full), r->dir, name);
    if (isdir ? u8_rmtree(full) : u8_remove(full)) r->bad = 1;
}

int u8_rmtree(const char *path)
{
    rm_ctx r;
    if (!u8_isdir(path)) return u8_remove(path);
    r.dir = path; r.bad = 0;
    u8_listdir(path, rm_one, &r);
    return (u8_rmdir(path) || r.bad) ? -1 : 0;
}

typedef struct { const char *dir; long long n; } size_ctx;

static void size_one(void *c, const char *rel)
{
    size_ctx *s = (size_ctx *)c; char full[1024]; long long n;
    u8_join(full, sizeof(full), s->dir, rel);
    if ((n = u8_filesize(full)) > 0) s->n += n;
}

long long u8_treesize(const char *path)
{
    size_ctx s;
    if (!u8_isdir(path)) return u8_filesize(path);
    s.dir = path; s.n = 0;
    u8_walk(path, size_one, &s);
    return s.n;
}

void u8_join(char *out, size_t n, const char *a, const char *b)
{
    size_t la = strlen(a);
    if (!la)
        snprintf(out, n, "%s", b);
    else if (a[la - 1] == '/' || a[la - 1] == '\\')
        snprintf(out, n, "%s%s", a, b);
    else
        snprintf(out, n, "%s" U8_SEP "%s", a, b);
}

int u8_mkdirs(const char *path)
{
    char p[1024]; size_t i, n = strlen(path);
    if (n == 0 || n >= sizeof(p)) return -1;
    memcpy(p, path, n + 1);
    /* one prefix at a time; intermediate errors (the drive "C:", the
     * server of a network path, folders that exist) do not count */
    for (i = 1; i < n; i++) {
        if (p[i] != '/' && p[i] != '\\') continue;
        if (p[i - 1] == '/' || p[i - 1] == '\\' || p[i - 1] == ':') continue;
        p[i] = 0;
        u8_mkdir(p);
        p[i] = path[i];
    }
    return u8_mkdir(p) == 0 && u8_isdir(p) ? 0 : -1;
}

typedef struct { const char *dir; int is; } long_ctx;

static void long_one(void *c, const char *rel)
{
    long_ctx *x = (long_ctx *)c; char full[1024];
    u8_join(full, sizeof(full), x->dir, rel);
    if (u8_full_len(full) > U8_PROGRAM_MAX) x->is = 1;
}

/* the files are the deepest entries: a folder too long holds one, or is
 * empty and then counts by itself only when it is path */
int u8_tree_long(const char *path)
{
    long_ctx x;
    if (u8_full_len(path) > U8_PROGRAM_MAX) return 1;
    x.dir = path; x.is = 0;
    if (u8_isdir(path)) u8_walk(path, long_one, &x);
    return x.is;
}

#ifdef _WIN32
#include <windows.h>

/* the caller frees it with free() */
static wchar_t *wide(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w;
    if (n <= 0) return NULL;
    w = (wchar_t *)malloc(n * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static char *narrow(const wchar_t *w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s;
    if (n <= 0) return NULL;
    s = (char *)malloc(n);
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

static int is_sep(wchar_t c) { return c == L'\\' || c == L'/'; }

/* The absolute form of a path, worked out here: GetFullPathNameW refuses a
 * relative path longer than 260 characters. "X:\..." and "\\server\share\..."
 * are taken as they are, anything else is under the current folder; '/'
 * becomes '\', "." and ".." are resolved, doubled separators dropped. The
 * caller frees it with free(); NULL if it cannot (then the path goes to
 * Windows as it was written) */
static wchar_t *absolute(const wchar_t *w)
{
    wchar_t *out, *o; const wchar_t *p = w; size_t root, cap; DWORD cwd = 0;
    int drive = w[0] && w[1] == L':' && is_sep(w[2]), unc = is_sep(w[0]) && is_sep(w[1]);
    if (w[0] && w[1] == L':' && !drive) return NULL;       /* "C:name", relative to that drive's folder */
    if (!drive && !unc && !(cwd = GetCurrentDirectoryW(0, NULL))) return NULL;
    cap = wcslen(w) + cwd + 4;
    if (!(out = (wchar_t *)malloc(cap * sizeof(wchar_t)))) return NULL;
    if (drive) { out[0] = w[0]; out[1] = L':'; out[2] = L'\\'; root = 3; p = w + 3; }
    else if (unc) { out[0] = out[1] = L'\\'; root = 2; p = w + 2; }
    else {
        if (!GetCurrentDirectoryW(cwd, out)) { free(out); return NULL; }
        root = is_sep(out[0]) && is_sep(out[1]) ? 2 : 3;
        if (is_sep(w[0])) { out[root] = 0; p = w + 1; }     /* "\name": the root of the current drive */
        else if (wcslen(out) > root) wcscat(out, L"\\");
    }
    if (drive || unc) out[root] = 0;
    o = out + wcslen(out);
    while (*p) {
        const wchar_t *e = p; size_t n;
        while (*e && !is_sep(*e)) e++;
        n = (size_t)(e - p);
        if (n == 2 && p[0] == L'.' && p[1] == L'.') {
            if (o > out + root) { o--; while (o > out + root && o[-1] != L'\\') o--; }
        } else if (n && !(n == 1 && p[0] == L'.')) {
            memcpy(o, p, n * sizeof(wchar_t)); o += n;
            if (*e) *o++ = L'\\';
        }
        p = *e ? e + 1 : e;
    }
    if (o > out + root && o[-1] == L'\\' && !is_sep(w[wcslen(w) - 1])) o--;
    *o = 0;
    return out;
}

/* A path for the W APIs. Short ones go as they are; from LONG_FROM on
 * (CreateDirectoryW stops at 248) the path is made absolute and gets the
 * \\?\ prefix, which lifts the limit to 32767: \\?\C:\..., \\?\Y:\...
 * for a mapped drive, \\?\UNC\server\share\... for a network path.
 * The caller frees it with free() */
#define LONG_FROM 240
static wchar_t *wpath(const char *path)
{
    wchar_t *w = wide(path), *full, *out; int unc;
    if (!w || !wcsncmp(w, L"\\\\?\\", 4)) return w;
    if (!(full = absolute(w))) return w;
    if (wcslen(full) < LONG_FROM) { free(full); return w; }
    unc = full[0] == L'\\' && full[1] == L'\\';
    if (!(out = (wchar_t *)malloc((wcslen(full) + 9) * sizeof(wchar_t)))) { free(full); return w; }
    wcscpy(out, unc ? L"\\\\?\\UNC\\" : L"\\\\?\\");
    wcscat(out, unc ? full + 2 : full);
    free(full); free(w);
    return out;
}

size_t u8_full_len(const char *path)
{
    wchar_t *w = wide(path), *full; size_t n;
    if (!w) return strlen(path);
    full = absolute(w);
    n = wcslen(full ? full : w);
    free(full); free(w);
    return n;
}

char *u8_to_cp(const char *s, unsigned cp)
{
    wchar_t *w = wide(s); char *out = NULL; int n;
    if (!w) return NULL;
    n = WideCharToMultiByte(cp, 0, w, -1, NULL, 0, NULL, NULL);
    if (n > 0 && (out = (char *)malloc(n)) != NULL && !WideCharToMultiByte(cp, 0, w, -1, out, n, NULL, NULL)) {
        free(out);
        out = NULL;
    }
    free(w);
    return out;
}

FILE *u8_fopen(const char *path, const char *mode)
{
    wchar_t *wp = wpath(path), *wm = wide(mode);
    FILE *f = (wp && wm) ? _wfopen(wp, wm) : NULL;
    free(wp); free(wm);
    return f;
}

int u8_mkdir(const char *path)
{
    wchar_t *wp = wpath(path); int ok;
    if (!wp) return -1;
    ok = CreateDirectoryW(wp, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
    free(wp);
    return ok ? 0 : -1;
}

int u8_remove(const char *path)
{
    wchar_t *wp = wpath(path); int ok;
    if (!wp) return -1;
    ok = DeleteFileW(wp);
    free(wp);
    return ok ? 0 : -1;
}

static int u8_rmdir(const char *path)
{
    wchar_t *wp = wpath(path); int ok;
    if (!wp) return -1;
    ok = RemoveDirectoryW(wp);
    free(wp);
    return ok ? 0 : -1;
}

static int g_rename_error;

int u8_rename_error(void) { return g_rename_error; }

/* A folder never replaces anything, so it goes without the flag: a file
 * server may refuse a "rename and replace" of a folder. And on a network
 * drive a folder cannot be renamed while a file inside is still open: with
 * SMB1 (all Windows XP speaks) the client closes a file a while after the
 * program did, so "access denied" and "in use" are tried again for some
 * seconds before giving up */
int u8_rename_replace(const char *from, const char *to)
{
    wchar_t *wf = wpath(from), *wt = wpath(to); int ok = 0, dir, i; DWORD at, e = 0;
    if (wf && wt) {
        at = GetFileAttributesW(wf);
        dir = at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY);
        for (i = 0; ; i++) {
            ok = MoveFileExW(wf, wt, dir ? 0 : MOVEFILE_REPLACE_EXISTING);
            if (ok) break;
            e = GetLastError();
            if (!dir || i >= 24 || (e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION)) break;
            Sleep(500);
        }
    } else e = ERROR_NOT_ENOUGH_MEMORY;
    g_rename_error = ok ? 0 : (int)e;
    free(wf); free(wt);
    return ok ? 0 : -1;
}

static DWORD attrs(const char *path)
{
    wchar_t *wp = wpath(path); DWORD a;
    if (!wp) return INVALID_FILE_ATTRIBUTES;
    a = GetFileAttributesW(wp);
    free(wp);
    return a;
}

int u8_exists(const char *path) { return attrs(path) != INVALID_FILE_ATTRIBUTES; }

int u8_isdir(const char *path)
{
    DWORD a = attrs(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

long long u8_filesize(const char *path)
{
    WIN32_FILE_ATTRIBUTE_DATA d; wchar_t *wp = wpath(path); BOOL ok;
    if (!wp) return -1;
    ok = GetFileAttributesExW(wp, GetFileExInfoStandard, &d);
    free(wp);
    if (!ok || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return -1;
    return ((long long)d.nFileSizeHigh << 32) | d.nFileSizeLow;
}

long long u8_mtime(const char *path)
{
    WIN32_FILE_ATTRIBUTE_DATA d; wchar_t *wp = wpath(path); BOOL ok; unsigned long long t;
    if (!wp) return -1;
    ok = GetFileAttributesExW(wp, GetFileExInfoStandard, &d);
    free(wp);
    if (!ok) return -1;
    /* 100 ns since 1601 */
    t = ((unsigned long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
    return (long long)(t / 10000000ULL) - 11644473600LL;
}

int u8_listdir(const char *dir, void (*fn)(void *, const char *, int), void *ctx)
{
    char pat[1024]; wchar_t *wp; WIN32_FIND_DATAW fd; HANDLE h;
    u8_join(pat, sizeof(pat), dir, "*");
    wp = wpath(pat);
    if (!wp) return -1;
    h = FindFirstFileW(wp, &fd);
    free(wp);
    if (h == INVALID_HANDLE_VALUE) return -1;
    do {
        char *name;
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        name = narrow(fd.cFileName);
        if (name) {
            fn(ctx, name, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
            free(name);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return 0;
}

int u8_scandir(const char *dir, void (*fn)(void *, const char *, int, long long, long long), void *ctx)
{
    char pat[1024]; wchar_t *wp; WIN32_FIND_DATAW fd; HANDLE h;
    u8_join(pat, sizeof(pat), dir, "*");
    wp = wpath(pat);
    if (!wp) return -1;
    h = FindFirstFileW(wp, &fd);
    free(wp);
    if (h == INVALID_HANDLE_VALUE) return -1;
    do {
        char *name; int isdir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        name = narrow(fd.cFileName);
        if (name) {
            fn(ctx, name, isdir, isdir ? 0 : (((long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow),
               ((long long)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime);
            free(name);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return 0;
}

#else
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

FILE *u8_fopen(const char *path, const char *mode) { return fopen(path, mode); }

char *u8_to_cp(const char *s, unsigned cp)
{
    size_t n = strlen(s) + 1; char *out = (char *)malloc(n);
    (void)cp;
    if (out) memcpy(out, s, n);
    return out;
}

int u8_mkdir(const char *path)
{
    return (mkdir(path, 0777) == 0 || errno == EEXIST) ? 0 : -1;
}

int u8_remove(const char *path) { return remove(path) == 0 ? 0 : -1; }

static int u8_rmdir(const char *path) { return rmdir(path) == 0 ? 0 : -1; }

static int g_rename_error;

int u8_rename_error(void) { return g_rename_error; }

int u8_rename_replace(const char *from, const char *to)
{
    int ok = rename(from, to) == 0;
    g_rename_error = ok ? 0 : errno;
    return ok ? 0 : -1;
}

int u8_exists(const char *path) { struct stat st; return stat(path, &st) == 0; }

int u8_isdir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

long long u8_filesize(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0 || S_ISDIR(st.st_mode)) return -1;
    return (long long)st.st_size;
}

long long u8_mtime(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long long)st.st_mtime : -1;
}

int u8_listdir(const char *dir, void (*fn)(void *, const char *, int), void *ctx)
{
    DIR *d = opendir(dir); struct dirent *e; char full[1024];
    if (!d) return -1;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        u8_join(full, sizeof(full), dir, e->d_name);
        fn(ctx, e->d_name, u8_isdir(full));
    }
    closedir(d);
    return 0;
}

int u8_scandir(const char *dir, void (*fn)(void *, const char *, int, long long, long long), void *ctx)
{
    DIR *d = opendir(dir); struct dirent *e; char full[1024]; struct stat st;
    if (!d) return -1;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        u8_join(full, sizeof(full), dir, e->d_name);
        if (stat(full, &st) != 0) continue;
        fn(ctx, e->d_name, S_ISDIR(st.st_mode), S_ISDIR(st.st_mode) ? 0 : (long long)st.st_size,
           (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec);
    }
    closedir(d);
    return 0;
}

size_t u8_full_len(const char *path)
{
    char cwd[1024]; size_t n = strlen(path);
    if (path[0] != '/' && getcwd(cwd, sizeof(cwd))) n += strlen(cwd) + 1;
    return n;
}
#endif
