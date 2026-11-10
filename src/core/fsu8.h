/* fsu8 - files and folders with UTF-8 names.
 * On Windows it converts to UTF-16 and uses the "W" APIs: a title with an
 * accented letter must be able to become a folder name.
 * Paths longer than Windows' 260 characters work too: a path that long is
 * made absolute and passed with the \\?\ prefix (\\?\UNC\ for a
 * \\server\share), which every function here does by itself. What does
 * not go through here cannot follow: the shell (the Recycle Bin, "open
 * with"), GDI+, and the command lines of SAMdisk and DiscImageCreator.
 * u8_full_len and U8_PROGRAM_MAX let their callers say so beforehand. */
#ifndef FSU8_H
#define FSU8_H
#include <stdio.h>
#include <stddef.h>

#ifdef _WIN32
#define U8_SEP "\\"
#else
#define U8_SEP "/"
#endif

FILE *u8_fopen(const char *path, const char *mode);
int   u8_mkdir(const char *path);              /* 0 created or already there */
int   u8_mkdirs(const char *path);             /* intermediate folders too; 0 if it exists at the end */
int   u8_remove(const char *path);             /* 0 ok */
int   u8_rename_replace(const char *from, const char *to);
/* why the last u8_rename_replace failed: the error of Windows (errno elsewhere), 0 if it did not */
int   u8_rename_error(void);
int   u8_exists(const char *path);             /* 1 if file or folder */
int   u8_isdir(const char *path);
long long u8_filesize(const char *path);       /* -1 if it does not exist */
/* when a file or folder was last written, in seconds since 1970 as the disk
 * (or the file server) reports it; -1 if it does not exist */
long long u8_mtime(const char *path);
/* calls fn for each entry, except . and .. ; 0 ok, -1 if the folder does not open */
int   u8_listdir(const char *dir,
                 void (*fn)(void *ctx, const char *name, int isdir), void *ctx);
/* the same with what the listing already knows about each entry, at no
 * further cost on a network drive: its size (0 for a folder) and a stamp
 * that changes when it is written again (not a time to show: its unit
 * depends on the system) */
int   u8_scandir(const char *dir,
                 void (*fn)(void *ctx, const char *name, int isdir, long long size, long long stamp),
                 void *ctx);
/* subfolders too: fn receives, for files only, the path relative to dir
 * with '/' as separator ("CD01/CD01.cue"); 0 ok, -1 if dir does not open */
int   u8_walk(const char *dir, void (*fn)(void *ctx, const char *rel), void *ctx);
/* removes a file, or a folder with everything in it; 0 ok */
int   u8_rmtree(const char *path);
/* bytes of a file, or of all the files in a folder; -1 if it does not exist */
long long u8_treesize(const char *path);
/* the UTF-8 text s in code page cp (the console of an Italian XP: 850);
 * characters missing there become '?'. Windows only: elsewhere a copy
 * of s. The caller frees it with free(); NULL on failure */
char *u8_to_cp(const char *s, unsigned cp);
/* the longest path the programs that do not go through here can open
 * (Windows' MAX_PATH, less its final zero) */
#define U8_PROGRAM_MAX 259
/* how long the path is once made absolute, in the units Windows counts
 * (UTF-16); elsewhere its bytes, with the current folder if it is relative */
size_t u8_full_len(const char *path);
/* 1 if path, or anything under it, is longer than U8_PROGRAM_MAX */
int   u8_tree_long(const char *path);
/* out = a + separator + b; an empty a gives just b */
void  u8_join(char *out, size_t n, const char *a, const char *b);

#endif
