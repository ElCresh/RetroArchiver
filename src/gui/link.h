/* link - a clickable web address in a dialog.
 *
 * Ours instead of the common controls' SysLink, which exists only from
 * comctl32 6 (XP): on Windows 2000 a dialog with a SysLink does not open
 * at all (seen on the ThinkPad 380Z, 2026-12-12). In the .rc:
 *     CONTROL "", ID, "RetroArchiverLink", WS_TABSTOP, x, y, w, h
 * then link_set. A click, Enter or Space opens the address with the
 * browser; the dialog gets no notification. */
#ifndef RA_LINK_H
#define RA_LINK_H

#include <windows.h>

#define RA_LINK_CLASS L"RetroArchiverLink"

/* once, before the first dialog that uses it */
void link_register(HINSTANCE inst);
/* the text shown and the address it opens (both copied) */
void link_set(HWND dlg, int id, const wchar_t *text, const wchar_t *url);

#endif
