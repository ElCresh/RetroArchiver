/* link - see link.h */
#include "gui/link.h"
#include <shellapi.h>
#include <stdlib.h>
#include <wchar.h>

typedef struct {
    HFONT font;       /* the dialog's, from WM_SETFONT */
    HFONT under;      /* the same, underlined: ours */
    wchar_t *url;
    RECT text;        /* where the text is, for the cursor and the click */
} link_state;

static link_state *state(HWND w) { return (link_state *)GetWindowLongPtrW(w, GWLP_USERDATA); }

static void set_font(link_state *s, HFONT f)
{
    LOGFONTW lf;
    if (s->under) DeleteObject(s->under);
    s->font = f; s->under = NULL;
    if (GetObjectW(f ? (HGDIOBJ)f : GetStockObject(DEFAULT_GUI_FONT), sizeof(lf), &lf)) {
        lf.lfUnderline = TRUE;
        s->under = CreateFontIndirectW(&lf);
    }
}

/* the background the parent gives its static texts (a themed tab page
 * paints its own) */
static void paint_back(HWND w, HDC dc, const RECT *r)
{
    HBRUSH b = (HBRUSH)SendMessageW(GetParent(w), WM_CTLCOLORSTATIC, (WPARAM)dc, (LPARAM)w);
    FillRect(dc, r, b ? b : GetSysColorBrush(COLOR_BTNFACE));
}

static void paint(HWND w, link_state *s)
{
    PAINTSTRUCT ps; RECT r; wchar_t t[400]; HGDIOBJ old;
    HDC dc = BeginPaint(w, &ps);
    GetClientRect(w, &r);
    GetWindowTextW(w, t, 400);
    paint_back(w, dc, &r);
    old = SelectObject(dc, s->under ? (HGDIOBJ)s->under : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(IsWindowEnabled(w) ? COLOR_HOTLIGHT : COLOR_GRAYTEXT));
    s->text = r;
    DrawTextW(dc, t, -1, &s->text, DT_SINGLELINE | DT_NOPREFIX | DT_CALCRECT);
    if (s->text.right > r.right) s->text.right = r.right;
    DrawTextW(dc, t, -1, &s->text, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (GetFocus() == w) DrawFocusRect(dc, &s->text);
    SelectObject(dc, old);
    EndPaint(w, &ps);
}

static void open_url(HWND w, link_state *s)
{
    if (s->url && s->url[0]) ShellExecuteW(GetParent(w), L"open", s->url, NULL, NULL, SW_SHOWNORMAL);
}

static int on_text(HWND w, link_state *s)
{
    POINT p;
    GetCursorPos(&p);
    ScreenToClient(w, &p);
    return PtInRect(&s->text, p);
}

static LRESULT CALLBACK link_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    link_state *s = state(w);
    switch (m) {
    case WM_NCCREATE:
        if (!(s = (link_state *)calloc(1, sizeof(*s)))) return FALSE;
        SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)s);
        break;
    case WM_NCDESTROY:
        if (s) {
            if (s->under) DeleteObject(s->under);
            free(s->url); free(s);
            SetWindowLongPtrW(w, GWLP_USERDATA, 0);
        }
        break;
    case WM_SETFONT:
        set_font(s, (HFONT)wp);
        if (LOWORD(lp)) InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_GETFONT: return (LRESULT)s->font;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paint(w, s); return 0;
    case WM_SETTEXT: case WM_ENABLE: case WM_SETFOCUS: case WM_KILLFOCUS: {
        LRESULT r = DefWindowProcW(w, m, wp, lp);
        InvalidateRect(w, NULL, TRUE);
        return r;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && on_text(w, s)) { SetCursor(LoadCursor(NULL, IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONDOWN: SetFocus(w); return 0;
    case WM_LBUTTONUP: if (on_text(w, s)) open_url(w, s); return 0;
    case WM_GETDLGCODE:
        /* Enter and Space are ours when we have the focus, not the
         * default button's */
        if (lp && ((MSG *)lp)->message == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_SPACE))
            return DLGC_WANTMESSAGE;
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_RETURN || wp == VK_SPACE) { open_url(w, s); return 0; }
        break;
    }
    return DefWindowProcW(w, m, wp, lp);
}

void link_register(HINSTANCE inst)
{
    WNDCLASSW c;
    ZeroMemory(&c, sizeof(c));
    c.lpfnWndProc = link_proc;
    c.hInstance = inst;
    c.hCursor = LoadCursor(NULL, IDC_ARROW);
    c.lpszClassName = RA_LINK_CLASS;
    RegisterClassW(&c);
}

void link_set(HWND dlg, int id, const wchar_t *text, const wchar_t *url)
{
    HWND w = GetDlgItem(dlg, id);
    link_state *s = w ? state(w) : NULL;
    if (!s) return;
    free(s->url);
    s->url = _wcsdup(url);
    SetWindowTextW(w, text);
}
