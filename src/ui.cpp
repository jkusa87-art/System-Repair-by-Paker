#include "ui.h"
#include "i18n.h"
#include <commctrl.h>
#include <windowsx.h>
#include <shellapi.h>
#include <functional>
#include <cmath>

template <class A, class B> static inline long max(A a, B b) { return (long)a > (long)b ? (long)a : (long)b; }
template <class A, class B> static inline long min(A a, B b) { return (long)a < (long)b ? (long)a : (long)b; }

Look ui;
static const wchar_t *KEY = L"Software\\Paker\\SystemRepair";
static int readPref(const wchar_t *name) { DWORD v = 0, n = sizeof v; RegGetValueW(HKEY_CURRENT_USER, KEY, name, RRF_RT_REG_DWORD, NULL, &v, &n); return (int)v; }
static void writePref(const wchar_t *name, DWORD v) { RegSetKeyValueW(HKEY_CURRENT_USER, KEY, name, REG_DWORD, &v, sizeof v); }
int uiLanguage() { return readPref(L"Language") - 1; } // -1: język systemu

static bool systemDark() { DWORD v = 1, n = sizeof v; RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &v, &n); return v == 0; }
static HMODULE lib(const wchar_t *name) { return LoadLibraryExW(name, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32); }
bool uiSystemThemeChanged() { return readPref(L"Theme") == 0 && systemDark() != ui.dark; }
void uiTheme(HWND w) {
    int t = readPref(L"Theme"); bool d = t == 2 || (t == 0 && systemDark()); HBRUSH a = ui.bBg, b = ui.bPanel;
    ui = d ? Look{RGB(11, 16, 27), RGB(20, 27, 42), RGB(31, 40, 58), RGB(38, 49, 71), RGB(243, 246, 251), RGB(179, 191, 211), RGB(100, 112, 138), RGB(249, 115, 22), RGB(16, 24, 40), RGB(62, 200, 130), RGB(94, 170, 255), RGB(247, 190, 70), RGB(255, 112, 112), true, 0, 0}
           : Look{RGB(246, 247, 250), RGB(255, 255, 255), RGB(255, 255, 255), RGB(225, 230, 238), RGB(16, 24, 40), RGB(75, 88, 112), RGB(150, 160, 178), RGB(249, 115, 22), RGB(16, 24, 40), RGB(18, 122, 74), RGB(26, 96, 176), RGB(150, 92, 0), RGB(190, 32, 32), false, 0, 0};
    ui.bBg = CreateSolidBrush(ui.bg); ui.bPanel = CreateSolidBrush(ui.panel); if (a) DeleteObject(a); if (b) DeleteObject(b);
    // brak tych bibliotek (WinRE, starsze wydania) oznacza tylko zwykły pasek tytułu i jasne listy rozwijane
    if (HMODULE m = lib(L"uxtheme.dll")) { typedef int(WINAPI * F)(int); if (F f = (F)(void *)GetProcAddress(m, MAKEINTRESOURCEA(135))) f(d ? 2 : 3); }
    if (HMODULE m = lib(L"dwmapi.dll")) { typedef HRESULT(WINAPI * F)(HWND, DWORD, LPCVOID, DWORD); if (F f = (F)(void *)GetProcAddress(m, "DwmSetWindowAttribute")) { BOOL v = d; f(w, 20, &v, sizeof v); } }
}
void uiDark(HWND c, const wchar_t *cls) {
    if (!ui.dark) return; typedef HRESULT(WINAPI * F)(HWND, LPCWSTR, LPCWSTR); HMODULE m = lib(L"uxtheme.dll"); F f = m ? (F)(void *)GetProcAddress(m, "SetWindowTheme") : NULL;
    if (f) f(c, !lstrcmpiW(cls, L"COMBOBOX") ? L"DarkMode_CFD" : L"DarkMode_Explorer", NULL);
}

void uiFill(HDC dc, RECT r, COLORREF c) { SetDCBrushColor(dc, c); FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
/* gładkie krawędzie bez GDI+ (w WinRE może go nie być): rysunek cztery razy większy, potem zmniejszony */
static const int K = 4;
static void smooth(HDC dc, RECT r, COLORREF behind, const std::function<void(HDC, int, int)> &draw) {
    int w = r.right - r.left, h = r.bottom - r.top; if (w <= 0 || h <= 0) return;
    HDC m = CreateCompatibleDC(dc); HBITMAP b = CreateCompatibleBitmap(dc, w * K, h * K); HGDIOBJ o = SelectObject(m, b); uiFill(m, {0, 0, w * K, h * K}, behind);
    draw(m, w * K, h * K); SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, NULL); StretchBlt(dc, r.left, r.top, w, h, m, 0, 0, w * K, h * K, SRCCOPY); SelectObject(m, o); DeleteObject(b); DeleteDC(m);
}
struct Tools { HDC dc; HGDIOBJ p, b; HPEN pen; Tools(HDC d, COLORREF line, int width, COLORREF fill, bool hollow = false) : dc(d) {
        LOGBRUSH l = {BS_SOLID, line, 0}; pen = width ? ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, width, &l, 0, NULL) : (HPEN)GetStockObject(NULL_PEN); p = SelectObject(dc, pen); SetDCBrushColor(dc, fill); b = SelectObject(dc, GetStockObject(hollow ? NULL_BRUSH : DC_BRUSH)); }
    ~Tools() { SelectObject(dc, p); SelectObject(dc, b); DeleteObject(pen); } };
void uiRound(HDC dc, RECT r, int radius, COLORREF fill, COLORREF border, COLORREF behind) {
    int w = r.right - r.left, h = r.bottom - r.top, e = min(radius, min(w, h) / 2 + 1); if (w <= 0 || h <= 0) return;
    // środek i boki zwykłym wypełnieniem, tylko rogi rysowane dokładnie
    uiFill(dc, r, fill); uiFill(dc, {r.left, r.top, r.right, r.top + 1}, border); uiFill(dc, {r.left, r.bottom - 1, r.right, r.bottom}, border); uiFill(dc, {r.left, r.top, r.left + 1, r.bottom}, border); uiFill(dc, {r.right - 1, r.top, r.right, r.bottom}, border);
    for (int c = 0; c < 4; c++) { RECT q = {c & 1 ? r.right - e : r.left, c & 2 ? r.bottom - e : r.top, 0, 0}; q.right = q.left + e; q.bottom = q.top + e;
        smooth(dc, q, behind, [&](HDC m, int, int) { Tools t(m, border, K, fill); int x = (r.left - q.left) * K + K / 2, y = (r.top - q.top) * K + K / 2, d = min(radius * 2, min(w, h)) * K; RoundRect(m, x, y, x + w * K - K + 1, y + h * K - K + 1, d, d); }); }
}
void uiCheck(HDC dc, RECT r, bool on, COLORREF c, COLORREF behind, COLORREF mark) {
    smooth(dc, r, behind, [&](HDC m, int w, int h) { { Tools t(m, c, w / 10, on ? c : behind); RoundRect(m, w / 16, h / 16, w - w / 16, h - h / 16, w / 3, h / 3); } if (on) { Tools t(m, mark, w / 8, mark, true); POINT p[] = {{w * 27 / 100, h * 52 / 100}, {w * 44 / 100, h * 68 / 100}, {w * 74 / 100, h * 34 / 100}}; Polyline(m, p, 3); } });
}
void uiMark(HDC dc, RECT r, int level, COLORREF c, COLORREF behind) {
    smooth(dc, r, behind, [&](HDC m, int w, int h) {
        auto X = [&](int v) { return w * v / 100; }; { Tools t(m, c, 0, c); if (level == 2) { POINT p[] = {{X(50), X(6)}, {X(98), X(92)}, {X(2), X(92)}}; Polygon(m, p, 3); } else Ellipse(m, 0, 0, w, h); }
        Tools t(m, behind, X(11), behind, true); (void)h;
        if (level == 0) { POINT p[] = {{X(28), X(52)}, {X(44), X(67)}, {X(73), X(35)}}; Polyline(m, p, 3); }
        else if (level == 1) { MoveToEx(m, X(50), X(47), NULL); LineTo(m, X(50), X(74)); MoveToEx(m, X(50), X(27), NULL); LineTo(m, X(50), X(28)); }
        else if (level == 2) { MoveToEx(m, X(50), X(38), NULL); LineTo(m, X(50), X(62)); MoveToEx(m, X(50), X(78), NULL); LineTo(m, X(50), X(79)); }
        else { MoveToEx(m, X(34), X(34), NULL); LineTo(m, X(66), X(66)); MoveToEx(m, X(66), X(34), NULL); LineTo(m, X(34), X(66)); } });
}
void uiGear(HDC dc, RECT r, COLORREF c, COLORREF behind) {
    int k = (r.right - r.left) * 22 / 100; InflateRect(&r, -k, -k);
    smooth(dc, r, behind, [&](HDC m, int w, int) {
        double cx = w / 2.0, o = w * .49, in = w * .37; POINT p[32]; for (int i = 0; i < 32; i++) { double a = (i - 1.5) * 3.14159265 / 16, rr = (i % 4 == 1 || i % 4 == 2) ? o : in; if (i % 4 == 1) a -= .03; if (i % 4 == 2) a += .03; p[i] = {(LONG)(cx + rr * cos(a)), (LONG)(cx + rr * sin(a))}; }
        { Tools t(m, c, 0, c); Polygon(m, p, 32); } Tools t(m, behind, 0, behind); int q = w * 17 / 100; Ellipse(m, w / 2 - q, w / 2 - q, w / 2 + q, w / 2 + q); });
}
void uiIcon(HDC dc, RECT r, int which, COLORREF c, COLORREF behind) {
    smooth(dc, r, behind, [&](HDC m, int w, int) {
        auto X = [&](int v) { return w * v / 24; }; Tools t(m, c, w / 12, c, true); auto L = [&](std::initializer_list<POINT> l) { POINT p[16]; int n = 0; for (auto q : l) p[n++] = {X(q.x), X(q.y)}; Polyline(m, p, n); };
        switch (which) {
        case 0: L({{2, 13}, {7, 13}, {10, 5}, {14, 20}, {17, 13}, {22, 13}}); break;                                                        // diagnoza
        case 1: L({{4, 20}, {13, 11}}); Arc(m, X(11), X(3), X(21), X(13), X(21), X(6), X(15), X(3)); L({{21, 6}, {17, 9}, {15, 7}, {18, 3}}); break;   // naprawy
        case 2: L({{3, 19}, {3, 5}, {9, 5}, {11, 8}, {21, 8}, {21, 19}, {3, 19}}); L({{12, 11}, {12, 16}}); L({{9, 14}, {12, 17}, {15, 14}}); break;  // kopia
        case 3: Rectangle(m, X(6), X(6), X(18), X(18)); for (int i : {9, 15}) { L({{i, 3}, {i, 6}}); L({{i, 18}, {i, 21}}); L({{3, i}, {6, i}}); L({{18, i}, {21, i}}); } break; // sterowniki
        case 4: RoundRect(m, X(7), X(9), X(17), X(22), X(4), X(4)); L({{9, 9}, {9, 3}, {15, 3}, {15, 9}}); break;                               // pendrive
        case 5: for (int a : {4, 14}) for (int b : {4, 14}) RoundRect(m, X(a), X(b), X(a + 6), X(b + 6), X(2), X(2)); break;                      // narzędzia
        case 6: L({{4, 7}, {9, 12}, {4, 17}}); L({{12, 18}, {20, 18}}); break;                                                               // wiersz polecenia
        default: Arc(m, X(4), X(4), X(20), X(20), X(17), X(5), X(20), X(12)); L({{17, 2}, {18, 6}, {14, 7}}); }                               // restart
    });
}

static LRESULT CALLBACK listProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR font) {
    if (m == WM_NOTIFY && ((NMHDR *)l)->hwndFrom == ListView_GetHeader(h) && ((NMHDR *)l)->code == NM_CUSTOMDRAW) {
        auto *d = (NMCUSTOMDRAW *)l; if (d->dwDrawStage == CDDS_PREPAINT) { RECT r; GetClientRect(d->hdr.hwndFrom, &r); uiFill(d->hdc, r, ui.panel); return CDRF_NOTIFYITEMDRAW; }
        if (d->dwDrawStage == CDDS_ITEMPREPAINT) { wchar_t t[100] = L""; HDITEMW i = {}; i.mask = HDI_TEXT; i.pszText = t; i.cchTextMax = 100; Header_GetItem(d->hdr.hwndFrom, d->dwItemSpec, &i); RECT r = d->rc; uiFill(d->hdc, r, ui.panel); uiFill(d->hdc, {r.left, r.bottom - 1, r.right, r.bottom}, ui.line); r.left += 6; SelectObject(d->hdc, (HFONT)font); SetBkMode(d->hdc, TRANSPARENT); SetTextColor(d->hdc, ui.mut); DrawTextW(d->hdc, t, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS); return CDRF_SKIPDEFAULT; }
    }
    return DefSubclassProc(h, m, w, l);
}
void uiHeader(HWND list, HFONT font) { SetWindowSubclass(list, listProc, 1, (DWORD_PTR)font); }

/* ===== flagi ===== */
static void flag(HDC dc, RECT r, int lang, COLORREF behind) {
    smooth(dc, r, behind, [&](HDC m, int w, int h) {
        HRGN g = CreateEllipticRgn(0, 0, w, h); SelectClipRgn(m, g); const COLORREF W = RGB(255, 255, 255), R = RGB(206, 32, 41), B = RGB(0, 57, 145);
        auto H3 = [&](COLORREF a, COLORREF b, COLORREF c) { uiFill(m, {0, 0, w, h / 3}, a); uiFill(m, {0, h / 3, w, h * 2 / 3}, b); uiFill(m, {0, h * 2 / 3, w, h}, c); };
        auto V3 = [&](COLORREF a, COLORREF b, COLORREF c) { uiFill(m, {0, 0, w / 3, h}, a); uiFill(m, {w / 3, 0, w * 2 / 3, h}, b); uiFill(m, {w * 2 / 3, 0, w, h}, c); };
        auto star = [&](int cx, int cy, int rr, COLORREF c) { POINT p[10]; for (int i = 0; i < 10; i++) { double a = -1.5708 + i * 0.628318, q = i % 2 ? rr * .4 : rr; p[i] = {(LONG)(cx + q * cos(a)), (LONG)(cy + q * sin(a))}; } Tools t(m, c, 0, c); Polygon(m, p, 10); };
        switch (lang) {
        case 0: uiFill(m, {0, 0, w, h / 2}, W); uiFill(m, {0, h / 2, w, h}, RGB(220, 20, 60)); break;
        case 1: { uiFill(m, {0, 0, w, h}, B); { Tools t(m, W, w / 5, W); MoveToEx(m, 0, 0, NULL); LineTo(m, w, h); MoveToEx(m, w, 0, NULL); LineTo(m, 0, h); } { Tools t(m, R, w / 14, R); MoveToEx(m, 0, 0, NULL); LineTo(m, w, h); MoveToEx(m, w, 0, NULL); LineTo(m, 0, h); }
                  uiFill(m, {w * 35 / 100, 0, w * 65 / 100, h}, W); uiFill(m, {0, h * 35 / 100, w, h * 65 / 100}, W); uiFill(m, {w * 42 / 100, 0, w * 58 / 100, h}, R); uiFill(m, {0, h * 42 / 100, w, h * 58 / 100}, R); break; }
        case 2: H3(RGB(20, 20, 20), RGB(221, 0, 0), RGB(255, 206, 0)); break;
        case 3: V3(B, W, R); break;
        case 4: uiFill(m, {0, 0, w, h}, RGB(198, 11, 30)); uiFill(m, {0, h / 4, w, h * 3 / 4}, RGB(255, 196, 0)); break;
        case 5: V3(RGB(0, 146, 70), W, R); break;
        case 6: { uiFill(m, {0, 0, w * 2 / 5, h}, RGB(0, 102, 0)); uiFill(m, {w * 2 / 5, 0, w, h}, RGB(255, 0, 0)); Tools t(m, RGB(255, 220, 0), 0, RGB(255, 220, 0)); int q = w / 6; Ellipse(m, w * 2 / 5 - q, h / 2 - q, w * 2 / 5 + q, h / 2 + q); break; }
        case 7: H3(RGB(174, 28, 40), W, RGB(33, 70, 139)); break;
        case 8: { uiFill(m, {0, 0, w, h / 2}, W); uiFill(m, {0, h / 2, w, h}, RGB(215, 20, 26)); Tools t(m, B, 0, B); POINT p[] = {{0, 0}, {w / 2, h / 2}, {0, h}}; Polygon(m, p, 3); break; }
        case 9: { H3(W, B, R); uiFill(m, {w * 22 / 100, h * 28 / 100, w * 52 / 100, h * 72 / 100}, W); uiFill(m, {w * 26 / 100, h * 32 / 100, w * 48 / 100, h * 68 / 100}, R); uiFill(m, {w * 35 / 100, h * 38 / 100, w * 39 / 100, h * 64 / 100}, W); uiFill(m, {w * 30 / 100, h * 45 / 100, w * 44 / 100, h * 49 / 100}, W); break; }
        case 10: uiFill(m, {0, 0, w, h / 2}, RGB(0, 87, 183)); uiFill(m, {0, h / 2, w, h}, RGB(255, 215, 0)); break;
        case 11: H3(W, B, R); break;
        case 12: { uiFill(m, {0, 0, w, h}, RGB(227, 10, 23)); { Tools t(m, W, 0, W); Ellipse(m, w * 20 / 100, h * 26 / 100, w * 68 / 100, h * 74 / 100); } { Tools t(m, 0, 0, RGB(227, 10, 23)); Ellipse(m, w * 32 / 100, h * 31 / 100, w * 70 / 100, h * 69 / 100); } star(w * 68 / 100, h / 2, w / 9, W); break; }
        default: uiFill(m, {0, 0, w, h}, RGB(222, 41, 16)); star(w * 38 / 100, h * 42 / 100, w / 5, RGB(255, 222, 0)); star(w * 66 / 100, h * 26 / 100, w / 14, RGB(255, 222, 0)); star(w * 74 / 100, h * 42 / 100, w / 14, RGB(255, 222, 0)); star(w * 70 / 100, h * 60 / 100, w / 14, RGB(255, 222, 0)); }
        SelectClipRgn(m, NULL); DeleteObject(g); Tools t(m, RGB(128, 138, 158), w / 22, 0, true); Ellipse(m, w / 40, h / 40, w - w / 40, h - h / 40); });
}

/* ===== okno ustawień: to samo w każdym programie Paker ===== */
static HWND dlg; static int D; static HFONT f1, f2; static UINT note; static HWND own; static std::wstring feedback;
static int Z(int v) { return MulDiv(v, D, 96); }
static const wchar_t *LANG[] = {L"Polski", L"English", L"Deutsch", L"Français", L"Español", L"Italiano", L"Português", L"Nederlands", L"Čeština", L"Slovenčina", L"Українська", L"Русский", L"Türkçe", L"中文"};
HWND uiDialog() { return dlg; }
static LRESULT CALLBACK setProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); uiFill((HDC)w, r, ui.bg); return 1; }
    if (m == WM_CTLCOLORSTATIC) { SetTextColor((HDC)w, ui.text); SetBkColor((HDC)w, ui.bg); return (LRESULT)ui.bBg; }
    if (m == WM_DRAWITEM) {
        auto *d = (DRAWITEMSTRUCT *)l; RECT r = d->rcItem; int id = (int)d->CtlID, theme = readPref(L"Theme"), lang = readPref(L"Language"); wchar_t t[80]; GetWindowTextW(d->hwndItem, t, 80);
        bool on = id < 10 ? id - 1 == theme : id < 40 ? id - 20 == lang : false, foc = d->itemState & ODS_FOCUS; HDC p = d->hDC, dc = CreateCompatibleDC(p); HBITMAP b = CreateCompatibleBitmap(p, r.right, r.bottom); HGDIOBJ o = SelectObject(dc, b), of = SelectObject(dc, on ? f2 : f1); uiFill(dc, r, ui.bg);
        if (id < 40 || id == 42) uiRound(dc, r, Z(9), ui.panel, on || foc ? ui.acc : ui.line, ui.bg);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, id == 40 || id == 41 ? ui.info : ui.text); RECT q = r;
        if (id > 20 && id < 40) { flag(dc, {Z(10), (r.bottom - Z(22)) / 2, Z(32), (r.bottom + Z(22)) / 2}, id - 21, ui.panel); q.left = Z(40); } 
        DrawTextW(dc, t, -1, &q, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | (id <= 20 || id == 42 ? DT_CENTER : DT_LEFT)); if (foc && (id == 40 || id == 41)) { SIZE s; GetTextExtentPoint32W(dc, t, lstrlenW(t), &s); uiFill(dc, {0, r.bottom - Z(4), s.cx, r.bottom - Z(3)}, ui.info); }
        BitBlt(p, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, of); SelectObject(dc, o); DeleteObject(b); DeleteDC(dc); return TRUE;
    }
    if (m == WM_COMMAND) {
        int id = LOWORD(w); if (id == IDCANCEL) { DestroyWindow(h); return 0; }
        if (id >= 1 && id <= 3 && HIWORD(w) == BN_CLICKED && l) writePref(L"Theme", id - 1); else if (id >= 20 && id < 35) { writePref(L"Language", id - 20); trReset(); }
        else if (id == 40) { ShellExecuteW(own, L"open", L"https://pakersoft.com/", NULL, NULL, SW_SHOWNORMAL); return 0; } else if (id == 41) { ShellExecuteW(own, L"open", feedback.c_str(), NULL, NULL, SW_SHOWNORMAL); return 0; }
        else if (id == 42) { std::wstring u = L"https://pakersoft.com/pomoc/?app=system-repair&lang="; for (const char *c = langCode(); *c; c++) u += (wchar_t)*c; u += ui.dark ? L"&theme=dark" : L"&theme=light"; ShellExecuteW(own, L"open", u.c_str(), NULL, NULL, SW_SHOWNORMAL); return 0; } else return 0;
        DestroyWindow(h); SendMessageW(own, note, 0, 0); uiSettings(own, D, f1, f2, note, feedback.c_str()); HWND n = GetDlgItem(dlg, id); if (n) SetFocus(n); return 0;
    }
    if (m == WM_CLOSE) { DestroyWindow(h); return 0; }
    if (m == WM_DESTROY) { dlg = NULL; EnableWindow(own, TRUE); SetForegroundWindow(own); return 0; }
    return DefWindowProcW(h, m, w, l);
}
void uiSettings(HWND owner, int dpi, HFONT font, HFONT bold, UINT changed, const wchar_t *fb) {
    if (dlg) return; std::wstring keep = fb; D = dpi; f1 = font; f2 = bold; note = changed; own = owner; feedback = keep; HINSTANCE hi = GetModuleHandleW(NULL);
    static bool reg = false; if (!reg) { WNDCLASSW c = {}; c.hInstance = hi; c.lpfnWndProc = setProc; c.lpszClassName = L"PakerSettings"; c.hCursor = LoadCursorW(NULL, IDC_ARROW); reg = RegisterClassW(&c) != 0; }
    int W = 470, H = 464; RECT r = {0, 0, Z(W), Z(H)}, o; const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU; AdjustWindowRect(&r, st, FALSE); GetWindowRect(owner, &o); int ww = r.right - r.left, hh = r.bottom - r.top;
    dlg = CreateWindowExW(WS_EX_CONTROLPARENT, L"PakerSettings", trl(L"Ustawienia"), st, (o.left + o.right - ww) / 2, (o.top + o.bottom - hh) / 2, ww, hh, owner, NULL, hi, NULL);
    if (HMODULE m = lib(L"dwmapi.dll")) { typedef HRESULT(WINAPI * F)(HWND, DWORD, LPCVOID, DWORD); if (F f = (F)(void *)GetProcAddress(m, "DwmSetWindowAttribute")) { BOOL v = ui.dark; f(dlg, 20, &v, sizeof v); } }
    auto add = [&](const wchar_t *t, int x, int y, int w, int h, int id) { HWND c = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, Z(x), Z(y), Z(w), Z(h), dlg, (HMENU)(INT_PTR)id, hi, NULL); SendMessageW(c, WM_SETFONT, (WPARAM)f1, 0); };
    const wchar_t *th[] = {L"System", L"Jasny", L"Ciemny"}; for (int i = 0; i < 3; i++) add(trl(th[i]), 14 + i * 149, 14, 143, 40, i + 1);
    add(trl(L"Język systemu"), 14, 70, 441, 40, 20); for (int i = 0; i < 14; i++) add(LANG[i], 14 + i % 3 * 149, 116 + i / 3 * 46, 143, 40, 21 + i);
    add(trl(L"Jak to działa"), 14, 362, 441, 40, 42);
    add(trl(L"Strona programu"), 14, 416, 200, 32, 40); add(trl(L"Prześlij uwagi"), 235, 416, 200, 32, 41);
    EnableWindow(owner, FALSE); ShowWindow(dlg, SW_SHOW);
}
