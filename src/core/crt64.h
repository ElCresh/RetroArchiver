/* crt64 - strtoll and strtoull of our own.
 *
 * MinGW sends strtoll/strtoull to msvcrt.dll's _strtoi64/_strtoui64,
 * which the msvcrt.dll of Windows 2000 lacks: the program does not even
 * start there ("entry point not found"). Its own sscanf calls them too
 * (__USE_MINGW_ANSI_STDIO). On Windows crt64.c defines strtoll and
 * strtoull on top of these, so the linker takes ours and never imports
 * the msvcrt ones; tests/check_imports.sh fails if they come back. */
#ifndef CRT64_H
#define CRT64_H

/* as the C standard says: blanks, sign, base 0 (0x, 0) or 2..36, the
 * value clamped with errno = ERANGE on overflow, end on the first unread
 * character (str itself when there is no number) */
unsigned long long ra_strtoull(const char *str, char **end, int base);
long long ra_strtoll(const char *str, char **end, int base);

#endif
