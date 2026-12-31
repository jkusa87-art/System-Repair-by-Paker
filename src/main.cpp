// System Repair by Paker – okno programu (czysty Win32: ten sam plik działa w Windows i w WinRE).
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <functional>
#include <string>
#include <vector>
#include "sys.h"
#include "ad.h"
#include "ui.h"
#include "i18n.h"
#include "wznow.h"
#include "paker-wersja.h"
template <class A, class B> static inline long max(A a, B b) { return (long)a > (long)b ? (long)a : (long)b; }
template <class A, class B> static inline long min(A a, B b) { return (long)a < (long)b ? (long)a : (long)b; }


// Tłumaczenie tekstów interfejsu (wybrany język albo język systemu, w razie braku angielski).
static inline int msgTr(HWND h, const wchar_t *t, const wchar_t *c, UINT f) { return ::MessageBoxW(h, trs(t).c_str(), trs(c).c_str(), f); }
static inline BOOL setTextTr(HWND h, const wchar_t *t) { return ::SetWindowTextW(h, trs(t).c_str()); }
#define MessageBoxW msgTr
#define SetWindowTextW setTextTr

#define VERSION L"0.4.3"
enum { B_DIAG = 100, B_REPORT, B_CMD, B_REBOOT, C_DISK, E_CONFIRM, B_MAKE, B_REFRESH, C_WIN, B_RUN, E_LOG, C_DWIN, L_DRV, B_DREMOVE, C_BWIN, C_USER, C_TARGET, B_BRUN, E_BLOG, B_AD, B_GEAR, B_POINT, B_CARDS, C_ACT = 200, B_NAV = 300, B_TOOL = 330, B_SET = 360 };
enum { M_STEP = WM_APP + 1, M_DIAG, M_USB, M_FIXLOG, M_FIXPLAN, M_FIXDONE, M_DRVLIST, M_DRVDONE, M_BLOG, M_BDONE, M_AD, M_REBUILD };
enum Page { P_DIAG, P_FIX, P_COPY, P_DRV, P_USB, P_TOOLS, P_COUNT };

static HINSTANCE inst;
static HWND wMain, wPage[P_COUNT], wCards, wStatus, wSum, wUsb, wCombo, wConfirm, wUsbStatus, wMake, wRefresh;
static HWND wFix, wWin, wLog, wRun, wAct[A_COUNT];
static int page = P_DIAG;
static bool chk[A_COUNT], wantPoint = true, done = false;
static std::vector<WinInstall> wins;
static std::wstring fixLog, summary;
static HFONT font, bold, big, small_;
static std::vector<Finding> findings;
static std::vector<UsbDisk> disks;
static std::wstring wimPath;
static bool busy = false, pe = false, demo = false;
static int dpi = 96;
static int S(int v) { return MulDiv(v, dpi, 96); }

static HWND ctl(const wchar_t *cls, const wchar_t *text, DWORD style, HWND parent, int id, HFONT f = NULL) {
    HWND c = CreateWindowExW(0, cls, trl(text), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, parent, (HMENU)(INT_PTR)id, inst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)(f ? f : font), TRUE);
    uiDark(c, cls);
    return c;
}
static HWND button(const wchar_t *text, HWND parent, int id) { return ctl(L"BUTTON", text, BS_OWNERDRAW | WS_TABSTOP, parent, id); }
static HWND label(const wchar_t *text, HWND parent, HFONT f = NULL) { return ctl(L"STATIC", text, SS_NOPREFIX, parent, 0, f); }
static void put(HWND h, int x, int y, int w, int hh) { if (h) MoveWindow(h, x, y, w, hh, TRUE); }
// szerokość przycisku dopasowana do napisu w każdym języku
static int wide(HWND h, int least = 120) {
    wchar_t t[200]; GetWindowTextW(h, t, 200); HDC dc = GetDC(h); HGDIOBJ o = SelectObject(dc, bold); SIZE s; GetTextExtentPoint32W(dc, t, lstrlenW(t), &s); SelectObject(dc, o); ReleaseDC(h, dc);
    return max(S(least), s.cx + S(32));
}
static std::wstring now() {
    SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64];
    swprintf(b, 64, L"%04d-%02d-%02d %02d:%02d, wersja " VERSION, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    return b;
}
static void post(HWND to, UINT m, const std::wstring &s) { PostMessageW(to, m, 0, (LPARAM) new std::wstring(s)); }
static void showPage(int p);
static void enable(bool on) {
    busy = !on;
    HWND all[] = {GetDlgItem(wMain, B_GEAR), GetDlgItem(wPage[P_DIAG], B_DIAG), GetDlgItem(wPage[P_DIAG], B_REPORT), wCards, wWin, wRun, wCombo, wConfirm, wMake, wRefresh,
                  GetDlgItem(wPage[P_DRV], C_DWIN), GetDlgItem(wPage[P_DRV], B_DREMOVE), GetDlgItem(wPage[P_COPY], C_BWIN), GetDlgItem(wPage[P_COPY], C_USER), GetDlgItem(wPage[P_COPY], C_TARGET), GetDlgItem(wPage[P_COPY], B_BRUN)};
    for (HWND h : all) if (h) EnableWindow(h, on);
}

// ---------------- diagnoza ----------------
static DWORD WINAPI diagThread(void *) {
    auto *r = new std::vector<Finding>(diagnose([](const std::wstring &s) { post(wMain, M_STEP, s); }));
    PostMessageW(wMain, M_DIAG, 0, (LPARAM)r);
    return 0;
}
static int cardTop = 0, cardSel = -1;
static std::vector<RECT> cardRect, cardBtn;
static void showSummary() {
    int bad = 0, warn = 0; for (auto &f : findings) { bad += f.level == BAD; warn += f.level == WARN; }
    summary = findings.empty() ? L"" : bad ? L"Znaleziono błędy do naprawy" : warn ? L"Jest kilka uwag" : L"Wszystko wygląda dobrze";
    SetWindowTextW(wSum, summary.empty() ? L"Sprawdź, co dolega Windows" : summary.c_str());
    if (!findings.empty()) SetWindowTextW(wStatus, (trs(L"Błędy: ") + std::to_wstring(bad) + L" · " + trs(L"Uwagi: ") + std::to_wstring(warn) + L" · " + trs(L"Diagnoza niczego nie zmieniła.")).c_str());
}
static void startDiag() {
    findings.clear(); cardTop = 0; cardSel = -1; InvalidateRect(wCards, NULL, TRUE); SetWindowTextW(wSum, L"Sprawdzam…");
    enable(false);
    CloseHandle(CreateThread(NULL, 0, diagThread, NULL, 0, NULL));
}
static void saveReport() {
    if (findings.empty()) { MessageBoxW(wMain, L"Najpierw zrób diagnozę.", L"Raport", MB_ICONINFORMATION); return; }
    std::wstring text = reportText(findings, now());
    if (pe) {
        std::wstring p = saveToRescueStick(text);
        MessageBoxW(wMain, p.empty() ? L"Nie znalazłem pendrive'a ratunkowego." : (trs(L"Zapisano: ") + p).c_str(), L"Raport", MB_ICONINFORMATION);
        return;
    }
    wchar_t file[MAX_PATH] = L"SystemRepair-raport.txt";
    OPENFILENAMEW o = {}; o.lStructSize = sizeof o; o.hwndOwner = wMain; o.lpstrFilter = L"Plik tekstowy\0*.txt\0";
    o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.lpstrDefExt = L"txt"; o.Flags = OFN_OVERWRITEPROMPT;
    if (!GetSaveFileNameW(&o)) return;
    bool ok = writeUtf8(file, text);
    if (!ok) MessageBoxW(wMain, L"Nie udało się zapisać pliku.", L"Raport", MB_ICONERROR);
}

static void refreshDisks() {
    SendMessageW(wCombo, CB_RESETCONTENT, 0, 0);
    disks = demo ? std::vector<UsbDisk>{{2, 15600000000ULL, true, false, false, L"Kingston DataTraveler", L"DEMO", true, false}} : usbDisks();
    for (auto &d : disks) {
        std::wstring s = L"Dysk " + std::to_wstring(d.number) + L": " + d.name + L" – " + sizeText(d.size), why;
        if (!usbAllowed(d, why)) s += L" (niedostępny: " + why + L")";
        SendMessageW(wCombo, CB_ADDSTRING, 0, (LPARAM)s.c_str());
    }
    SetWindowTextW(wUsbStatus, disks.empty() ? L"Nie widzę pendrive'a. Włóż go i kliknij „Odśwież”." : L"Wybierz pendrive.");
}

struct Job { UsbDisk d; std::wstring wim; };
static DWORD WINAPI usbThread(void *p) {
    Job *j = (Job *)p;
    post(wUsb, M_USB, makeUsb(j->d, j->wim, [](const std::wstring &s) { post(wUsb, M_STEP, s); }));
    delete j;
    return 0;
}
static void startUsb() {
    int i = (int)SendMessageW(wCombo, CB_GETCURSEL, 0, 0);
    std::wstring why;
    if (i < 0 || i >= (int)disks.size()) { MessageBoxW(wMain, L"Wybierz pendrive z listy.", L"Pendrive", MB_ICONINFORMATION); return; }
    if (!usbAllowed(disks[i], why)) { MessageBoxW(wMain, (trs(L"Tego dysku nie skasuję: ") + why + L".").c_str(), L"Pendrive", MB_ICONWARNING); return; }
    wchar_t c[16]; GetWindowTextW(wConfirm, c, 16);
    bool yes = false; for (auto w : {L"tak", L"yes", L"ja", L"oui", L"sí", L"si", L"sì", L"sim", L"ano", L"áno", L"так", L"да", L"evet", L"是"}) yes = yes || lower(c) == w; // słowo z podpowiedzi w każdym języku
    if (!yes) { MessageBoxW(wMain, L"Wpisz TAK, żeby potwierdzić skasowanie pendrive'a.", L"Pendrive", MB_ICONINFORMATION); return; }
    if (wimPath.empty()) {
        wchar_t file[MAX_PATH] = L"";
        OPENFILENAMEW o = {}; o.lStructSize = sizeof o; o.hwndOwner = wMain; o.lpstrFilter = L"Obraz WinRE/WinPE (*.wim)\0*.wim\0";
        o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.Flags = OFN_FILEMUSTEXIST;
        o.lpstrTitle = L"Nie znalazłem Winre.wim – wskaż go (albo boot.wim z instalatora Windows)";
        if (!GetOpenFileNameW(&o)) return;
        wimPath = file;
    }
    const auto &d = disks[i];
    std::wstring confirm = trs(L"Cała zawartość dysku ") + std::to_wstring(d.number) + L": " + d.name +
        L" (" + sizeText(d.size) + L")" + trs(L", numer seryjny ") + d.serial + trs(L", zostanie skasowana. Czy na pewno?");
    if (MessageBoxW(wMain, confirm.c_str(), L"Potwierdź wybrany nośnik", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    enable(false);
    CloseHandle(CreateThread(NULL, 0, usbThread, new Job{disks[i], wimPath}, 0, NULL));
}


// Wyniki jako kafelki: kolor i znak mówią, czy jest dobrze, a „Napraw” prowadzi do właściwej naprawy.
static int layoutCards(HDC dc, int W) { // zwraca łączną wysokość
    cardRect.clear(); cardBtn.clear(); int y = S(4);
    HGDIOBJ old = SelectObject(dc, bold); SIZE bs; const wchar_t *bt = trl(L"Napraw"); GetTextExtentPoint32W(dc, bt, lstrlenW(bt), &bs);
    for (auto &f : findings) {
        bool fix = fixFor(f) >= 0; int bw = fix ? max(S(96), bs.cx + S(28)) : 0, tw = W - S(60) - (fix ? bw + S(20) : S(14));
        RECT a = {0, 0, tw, 0}, b = {0, 0, tw, 0}; std::wstring t = trs(f.text), h = trs(f.hint);
        SelectObject(dc, bold); DrawTextW(dc, t.c_str(), -1, &a, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
        SelectObject(dc, font); if (!h.empty()) DrawTextW(dc, h.c_str(), -1, &b, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
        int hh = max(S(62), a.bottom + b.bottom + S(38));
        cardRect.push_back({0, y, W, y + hh}); cardBtn.push_back(fix ? RECT{W - bw - S(12), y + (hh - S(34)) / 2, W - S(12), y + (hh + S(34)) / 2} : RECT{}); y += hh + S(8);
    }
    SelectObject(dc, old); return y;
}
static void openFixFor(int action) { for (int a = 0; a < A_COUNT; a++) chk[a] = a == action; showPage(P_FIX); }
static LRESULT CALLBACK cardsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static int total = 0; RECT r; GetClientRect(h, &r);
    auto scroll = [&](int to) { cardTop = max(0, min(to, max(0, total - (int)r.bottom))); InvalidateRect(h, NULL, FALSE); };
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC p = BeginPaint(h, &ps), dc = CreateCompatibleDC(p); HBITMAP bm = CreateCompatibleBitmap(p, max(1L, r.right), max(1L, r.bottom)); HGDIOBJ ob = SelectObject(dc, bm); uiFill(dc, r, ui.bg); SetBkMode(dc, TRANSPARENT);
        HGDIOBJ of = SelectObject(dc, font);
        if (findings.empty()) { RECT t = {S(20), r.bottom / 2 - S(40), r.right - S(20), r.bottom / 2 + S(60)}; SetTextColor(dc, ui.mut); DrawTextW(dc, trl(busy ? L"To potrwa chwilę." : L"Diagnoza sprawdza rozruch, aktualizacje i pliki Windows. Niczego nie zmienia."), -1, &t, DT_CENTER | DT_WORDBREAK); }
        else {
            total = layoutCards(dc, r.right); int W = r.right - (total > r.bottom ? S(12) : 0); if (W != r.right) total = layoutCards(dc, W);
            cardTop = max(0, min(cardTop, max(0, total - (int)r.bottom)));
            static const wchar_t *names[] = {L"OK", L"Info", L"Uwaga", L"Błąd"};
            for (size_t i = 0; i < findings.size(); i++) {
                Finding &f = findings[i]; RECT c = cardRect[i]; OffsetRect(&c, 0, -cardTop); if (c.bottom < 0 || c.top > r.bottom) continue;
                COLORREF k = f.level == OK ? ui.ok : f.level == INFO ? ui.info : f.level == WARN ? ui.warn : ui.bad;
                uiRound(dc, c, S(12), ui.panel, (int)i == cardSel && GetFocus() == h ? ui.acc : ui.line, ui.bg);
                uiMark(dc, {c.left + S(14), c.top + S(16), c.left + S(40), c.top + S(42)}, f.level, k, ui.panel);
                bool fix = cardBtn[i].right > 0; int tr = fix ? cardBtn[i].left - S(12) : c.right - S(14);
                RECT t = {c.left + S(52), c.top + S(8), tr, c.top + S(26)}; SelectObject(dc, small_); SetTextColor(dc, k); DrawTextW(dc, (trs(names[f.level]) + L" · " + trs(f.area)).c_str(), -1, &t, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                t = {t.left, c.top + S(26), tr, c.bottom}; SelectObject(dc, bold); SetTextColor(dc, ui.text); int th = DrawTextW(dc, trs(f.text).c_str(), -1, &t, DT_WORDBREAK | DT_NOPREFIX);
                if (!f.hint.empty()) { t = {t.left, c.top + S(28) + th, tr, c.bottom}; SelectObject(dc, font); SetTextColor(dc, ui.mut); DrawTextW(dc, trs(f.hint).c_str(), -1, &t, DT_WORDBREAK | DT_NOPREFIX); }
                if (fix) { RECT b = cardBtn[i]; OffsetRect(&b, 0, -cardTop); uiRound(dc, b, S(9), ui.acc, ui.acc, ui.panel); SelectObject(dc, bold); SetTextColor(dc, ui.onAcc); DrawTextW(dc, trl(L"Napraw"), -1, &b, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
            }
            if (total > r.bottom) { int H = r.bottom, bh = max(S(30), (int)MulDiv(H, H, total)), y = MulDiv(H - bh, cardTop, total - H); uiRound(dc, {r.right - S(7), y, r.right - S(1), y + bh}, S(6), ui.line, ui.line, ui.bg); }
        }
        SelectObject(dc, of); BitBlt(p, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); EndPaint(h, &ps); return 0;
    }
    case WM_MOUSEWHEEL: scroll(cardTop - GET_WHEEL_DELTA_WPARAM(w) * S(70) / 120); return 0;
    case WM_SETCURSOR: { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); p.y += cardTop; for (auto &b : cardBtn) if (PtInRect(&b, p)) { SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE; } break; }
    case WM_LBUTTONDOWN: { SetFocus(h); POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l) + cardTop}; for (size_t i = 0; i < cardRect.size(); i++) { if (PtInRect(&cardBtn[i], p)) { openFixFor(fixFor(findings[i])); return 0; } if (PtInRect(&cardRect[i], p)) cardSel = (int)i; } InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_SETFOCUS: if (cardSel < 0 && !findings.empty()) cardSel = 0; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_KILLFOCUS: InvalidateRect(h, NULL, FALSE); return 0;
    case WM_GETDLGCODE: return DLGC_WANTARROWS | (w == VK_RETURN ? DLGC_WANTMESSAGE : 0);
    case WM_KEYDOWN:
        if (findings.empty()) return 0;
        if (w == VK_RETURN || w == VK_SPACE) { if (cardSel >= 0 && fixFor(findings[cardSel]) >= 0) openFixFor(fixFor(findings[cardSel])); return 0; }
        if (w == VK_DOWN || w == VK_UP) { cardSel = max(0, min((int)findings.size() - 1, cardSel + (w == VK_DOWN ? 1 : -1))); if (cardSel < (int)cardRect.size()) { RECT c = cardRect[cardSel]; if (c.top < cardTop) scroll(c.top - S(4)); else if (c.bottom > cardTop + r.bottom) scroll(c.bottom - r.bottom + S(4)); } InvalidateRect(h, NULL, FALSE); }
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static LRESULT pageMsg(HWND h, UINT m, WPARAM w, LPARAM l, bool &hit);
static LRESULT CALLBACK usbProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static HWND text, ask;
    if (m == WM_CREATE) {
        wUsb = h; text = label(L"Z takiego pendrive'a uruchomisz komputer, którego Windows nie startuje, i naprawisz go tym samym programem. Pendrive zostanie w całości skasowany. Obraz ratunkowy pochodzi z tego komputera (tryb UEFI).", h);
        wCombo = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, h, C_DISK); wRefresh = button(L"Odśwież", h, B_REFRESH);
        ask = label(L"Wpisz TAK, żeby potwierdzić:", h); wConfirm = ctl(L"EDIT", L"", WS_BORDER | WS_TABSTOP, h, E_CONFIRM);
        wMake = button(L"Utwórz pendrive", h, B_MAKE); wUsbStatus = label(L"", h, bold); return 0;
    }
    if (m == WM_SIZE) {
        int W = LOWORD(l), b = wide(wRefresh, 100); put(text, 0, 0, W, S(66)); put(wCombo, 0, S(78), W - b - S(10), S(220)); put(wRefresh, W - b, S(76), b, S(34));
        put(ask, 0, S(128), W - S(120), S(22)); put(wConfirm, 0, S(152), S(110), S(28)); put(wMake, 0, S(196), wide(wMake, 170), S(38)); put(wUsbStatus, 0, S(248), W, S(60)); return 0;
    }
    if (m == WM_COMMAND) {
        if (LOWORD(w) == B_MAKE && !busy) startUsb();
        if (LOWORD(w) == B_REFRESH && !busy) { SetWindowTextW(wConfirm, L""); refreshDisks(); }
        if (LOWORD(w) == C_DISK && HIWORD(w) == CBN_SELCHANGE && !busy) SetWindowTextW(wConfirm, L"");
        return 0;
    }
    if (m == M_STEP) { auto *s = (std::wstring *)l; SetWindowTextW(wUsbStatus, s->c_str()); delete s; return 0; }
    if (m == M_USB) {
        auto *s = (std::wstring *)l;
        enable(true); SetWindowTextW(wConfirm, L""); refreshDisks();
        if (s->empty()) {
            SetWindowTextW(wUsbStatus, L"Gotowe.");
            MessageBoxW(h, L"Pendrive ratunkowy jest gotowy.\n\nUruchom z niego komputer (menu rozruchu, zwykle F12, F11, F9 albo Esc) w trybie UEFI.", L"Gotowe", MB_ICONINFORMATION);
        } else { SetWindowTextW(wUsbStatus, L"Nie udało się."); MessageBoxW(h, s->c_str(), L"Pendrive", MB_ICONERROR); }
        delete s; return 0;
    }
    bool hit = false; LRESULT r = pageMsg(h, m, w, l, hit); return hit ? r : DefWindowProcW(h, m, w, l);
}

// ---------------- okno napraw ----------------
struct Fix { WinInstall w; std::vector<std::pair<Action, std::wstring>> steps; std::wstring skipped; bool point = false; };

static void addLog(const std::wstring &s) {
    std::wstring t = s;
    while (!t.empty() && (t.back() == L'\n' || t.back() == L'\r')) t.pop_back();
    t += L"\r\n";
    fixLog += t;
    int n = GetWindowTextLengthW(wLog);
    SendMessageW(wLog, EM_SETSEL, n, n);
    SendMessageW(wLog, EM_REPLACESEL, FALSE, (LPARAM)t.c_str());
}
static DWORD WINAPI planThread(void *p) {
    Fix *f = (Fix *)p;
    std::vector<std::pair<Action, std::wstring>> ready;
    for (auto &s : f->steps) {
        std::wstring why, plan = planAction(s.first, f->w, why);
        if (plan.empty()) f->skipped += std::wstring(ACTIONS[s.first].title) + L": " + why + L"\r\n";
        else ready.push_back({s.first, plan});
    }
    f->steps = ready;
    PostMessageW(wFix, M_FIXPLAN, 0, (LPARAM)f);
    return 0;
}
static DWORD WINAPI fixThread(void *p) {
    Fix *f = (Fix *)p;
    int failed = 0;
    if (f->point) {
        post(wFix, M_FIXLOG, L"▶ " + trs(L"Punkt przywracania systemu") + L"…");
        post(wFix, M_FIXLOG, restorePoint() ? L"✔ gotowe" : L"Nie udało się utworzyć punktu przywracania (może być wyłączony w Windows).");
    }
    for (auto &s : f->steps) {
        post(wFix, M_FIXLOG, L"▶ " + trs(ACTIONS[s.first].title) + trs(L"… (to może potrwać)"));
        bool ok = runAction(s.first, f->w, s.second, [](const std::wstring &t) { post(wFix, M_FIXLOG, t); });
        failed += !ok;
        post(wFix, M_FIXLOG, ok ? L"✔ gotowe" : L"✖ nie udało się");
    }
    delete f;
    PostMessageW(wFix, M_FIXDONE, failed, 0);
    return 0;
}
static bool canRun(int a) { int i = (int)SendMessageW(wWin, CB_GETCURSEL, 0, 0); return i >= 0 && i < (int)wins.size() && (wins[i].online ? ACTIONS[a].online : ACTIONS[a].offline); }
static bool onlineSelected() { int i = (int)SendMessageW(wWin, CB_GETCURSEL, 0, 0); return i >= 0 && i < (int)wins.size() && wins[i].online; }
static void fixEnable(bool on) {
    enable(on);
    for (int a = 0; a < A_COUNT; a++) { bool can = canRun(a); if (!can) chk[a] = false; EnableWindow(wAct[a], on && can); InvalidateRect(wAct[a], NULL, FALSE); }
    HWND p = GetDlgItem(wFix, B_POINT); EnableWindow(p, on && onlineSelected()); InvalidateRect(p, NULL, FALSE);
}
static void startFix() {
    int i = (int)SendMessageW(wWin, CB_GETCURSEL, 0, 0);
    if (i < 0 || i >= (int)wins.size()) return;
    Fix *f = new Fix{wins[i], {}, L"", wantPoint && wins[i].online && !demo};
    for (int a = 0; a < A_COUNT; a++)
        if (chk[a]) f->steps.push_back({(Action)a, L""});
    if (f->steps.empty()) { MessageBoxW(wMain, L"Zaznacz przynajmniej jedną naprawę.", L"Naprawy", MB_ICONINFORMATION); delete f; return; }
    fixEnable(false); done = false;
    addLog(L"Przygotowuję…");
    CloseHandle(CreateThread(NULL, 0, planThread, f, 0, NULL));
}
static void confirmFix(Fix *f) {
    if (!f->skipped.empty()) addLog(trs(L"Pominięte:\r\n") + f->skipped);
    if (f->steps.empty()) { delete f; fixEnable(true); return; }
    std::wstring q = L"System: " + f->w.name + trs(L"\n\nZostanie wykonane:\n");
    for (auto &s : f->steps)
        q += L"• " + trs(ACTIONS[s.first].title) + (s.first == A_UNINSTALL ? L":\n   " + s.second : L"") + L"\n";
    q += trs(L"\nTe operacje zmieniają system. Miej kopię ważnych danych, a przy zaszyfrowanym dysku – klucz BitLocker.\n\nKontynuować?");
    if (MessageBoxW(wMain, q.c_str(), L"Naprawy", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        addLog(trs(L"Anulowano – nic nie zmieniono.")); delete f; fixEnable(true); return;
    }
    addLog(f->w.name + L", " + now());
    CloseHandle(CreateThread(NULL, 0, fixThread, f, 0, NULL));
}
static LRESULT CALLBACK fixProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CREATE) {
        wFix = h; wWin = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, h, C_WIN);
        for (int a = 0; a < A_COUNT; a++) wAct[a] = button(ACTIONS[a].title, h, C_ACT + a);
        button(L"Najpierw utwórz punkt przywracania", h, B_POINT); wRun = button(L"Wykonaj zaznaczone", h, B_RUN);
        wLog = ctl(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, h, E_LOG); if (!fixLog.empty()) ::SetWindowTextW(wLog, fixLog.c_str()); return 0;
    }
    if (m == WM_SIZE) {
        int W = LOWORD(l), H = HIWORD(l), y = S(44), n = W >= S(620) ? 2 : 1, cw = (W - (n - 1) * S(8)) / n, rh = S(66); put(wWin, 0, S(2), W, S(220));
        for (int a = 0; a < A_COUNT; a++) put(wAct[a], (a % n) * (cw + S(8)), y + (a / n) * (rh + S(6)), cw, rh);
        y += (A_COUNT + n - 1) / n * (rh + S(6)) + S(4); int b = wide(wRun, 180); put(wRun, 0, y, b, S(38)); put(GetDlgItem(h, B_POINT), b + S(12), y, W - b - S(12), S(38)); y += S(48); put(wLog, 0, y, W, max(S(40), H - y)); return 0;
    }
    if (m == WM_COMMAND) {
        int id = LOWORD(w);
        if (id == B_RUN && !busy) startFix();
        if (id == C_WIN && HIWORD(w) == CBN_SELCHANGE) fixEnable(true);
        if (id == B_POINT) { wantPoint = !wantPoint; InvalidateRect((HWND)l, NULL, FALSE); }
        if (id >= C_ACT && id < C_ACT + A_COUNT) { chk[id - C_ACT] = !chk[id - C_ACT]; InvalidateRect((HWND)l, NULL, FALSE); }
        return 0;
    }
    if (m == M_FIXLOG) { auto *s = (std::wstring *)l; addLog(trs(*s)); delete s; return 0; }
    if (m == M_FIXPLAN) { confirmFix((Fix *)l); return 0; }
    if (m == M_FIXDONE) {
        addLog(w ? trs(L"Zakończono, nieudane kroki: ") + std::to_wstring(w) : trs(L"Zakończono. Uruchom komputer ponownie i zrób diagnozę."));
        if (pe) saveToRescueStick(fixLog);
        done = true; fixEnable(true);
        return 0;
    }
    bool hit = false; LRESULT r = pageMsg(h, m, w, l, hit); return hit ? r : DefWindowProcW(h, m, w, l);
}

// ---------------- wspólne ----------------
static void appendLog(HWND edit, const std::wstring &s) {
    std::wstring t = s;
    while (!t.empty() && (t.back() == L'\n' || t.back() == L'\r')) t.pop_back();
    t += L"\r\n";
    int n = GetWindowTextLengthW(edit);
    SendMessageW(edit, EM_SETSEL, n, n);
    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)t.c_str());
}
static bool loadInstalls() {
    if (wins.empty()) wins = demo ? std::vector<WinInstall>{{L"C:\\", L"Windows 11 (kompilacja 26100) na C:", 0, true}} : installs();
    if (wins.empty()) MessageBoxW(wMain, L"Nie widzę żadnej instalacji Windows (sprawdź BitLocker i sterowniki dysku).", L"System Repair", MB_ICONWARNING);
    return !wins.empty();
}
static void fillInstalls(HWND combo) {
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (auto &x : wins) SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)(x.name + (x.online ? L" " + trs(L"(uruchomiony)") : L"")).c_str());
    SendMessageW(combo, CB_SETCURSEL, 0, 0);
}
static int selected(HWND combo) { return (int)SendMessageW(combo, CB_GETCURSEL, 0, 0); }

// ---------------- sterowniki ----------------
static HWND wDrv, wDWin, wDList, wDStatus, wDRemove;
static std::vector<Driver> drivers;
struct DrvJob { WinInstall w; std::vector<Driver> list; bool ok; std::wstring log; };

static void drvEnable(bool on) { enable(on); for (HWND h : {wDWin, wDRemove, wDList}) EnableWindow(h, on); }
static DWORD WINAPI drvListThread(void *p) {
    DrvJob *j = (DrvJob *)p;
    j->ok = listDrivers(j->w, j->list);
    PostMessageW(wDrv, M_DRVLIST, 0, (LPARAM)j);
    return 0;
}
static DWORD WINAPI drvRemoveThread(void *p) {
    DrvJob *j = (DrvJob *)p;
    j->ok = removeDriver(j->w, j->list[0], [j](const std::wstring &t) { j->log += t + L"\n"; });
    PostMessageW(wDrv, M_DRVDONE, 0, (LPARAM)j);
    return 0;
}
static void loadDrivers() {
    int i = selected(wDWin);
    if (i < 0 || i >= (int)wins.size()) return;
    drivers.clear(); ListView_DeleteAllItems(wDList);
    drvEnable(false);
    SetWindowTextW(wDStatus, L"Czytam listę sterowników…");
    CloseHandle(CreateThread(NULL, 0, drvListThread, new DrvJob{wins[i], {}, false, L""}, 0, NULL));
}
static void removeSelected() {
    int i = selected(wDWin), d = ListView_GetNextItem(wDList, -1, LVNI_SELECTED);
    if (d < 0 || d >= (int)drivers.size() || i < 0) { MessageBoxW(wMain, L"Zaznacz sterownik na liście.", L"Sterowniki", MB_ICONINFORMATION); return; }
    Driver &x = drivers[d];
    if (driverProtected(x)) { MessageBoxW(wMain, L"To sterownik potrzebny do startu systemu – nie usunę go.", L"Sterowniki", MB_ICONWARNING); return; }
    std::wstring q = trs(L"Usunąć sterownik?\n\n") + x.provider + L" – " + x.cls + L"\n" + x.original + L" (" + x.published + L"), " + x.version +
                     trs(L"\n\nUrządzenie może przestać działać, dopóki nie zainstalujesz innej wersji sterownika.");
    if (MessageBoxW(wMain, q.c_str(), L"Sterowniki", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    drvEnable(false);
    SetWindowTextW(wDStatus, L"Usuwam…");
    CloseHandle(CreateThread(NULL, 0, drvRemoveThread, new DrvJob{wins[i], {x}, false, L""}, 0, NULL));
}
static LRESULT CALLBACK drvProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CREATE) {
        wDrv = h; wDWin = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, h, C_DWIN);
        wDList = ctl(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, h, L_DRV);
        ListView_SetExtendedListViewStyle(wDList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        ListView_SetBkColor(wDList, ui.panel); ListView_SetTextBkColor(wDList, ui.panel); ListView_SetTextColor(wDList, ui.text); uiHeader(wDList, font);
        const wchar_t *cols[] = {L"Dodany", L"Rodzaj", L"Producent", L"Plik"};
        for (int i = 0; i < 4; i++) { LVCOLUMNW c = {}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)trl(cols[i]); c.cx = S(100); ListView_InsertColumn(wDList, i, &c); }
        wDStatus = label(L"", h); wDRemove = button(L"Usuń zaznaczony…", h, B_DREMOVE); return 0;
    }
    if (m == WM_SIZE) {
        int W = LOWORD(l), H = HIWORD(l), b = wide(wDRemove, 170); put(wDWin, 0, S(2), W, S(220)); put(wDList, 0, S(42), W, max(S(60), H - S(94)));
        put(wDStatus, 0, H - S(42), W - b - S(12), S(42)); put(wDRemove, W - b, H - S(40), b, S(38)); int c = W - GetSystemMetrics(SM_CXVSCROLL) - S(4) - S(100);
        ListView_SetColumnWidth(wDList, 0, S(100)); ListView_SetColumnWidth(wDList, 1, c * 24 / 100); ListView_SetColumnWidth(wDList, 2, c * 42 / 100); ListView_SetColumnWidth(wDList, 3, c * 34 / 100); return 0;
    }
    if (m == WM_COMMAND) {
        if (LOWORD(w) == C_DWIN && HIWORD(w) == CBN_SELCHANGE && !busy) loadDrivers();
        if (LOWORD(w) == B_DREMOVE && !busy) removeSelected();
        return 0;
    }
    if (m == M_DRVLIST) {
        DrvJob *j = (DrvJob *)l;
        drvEnable(true);
        drivers = j->list;
        for (size_t i = 0; i < drivers.size(); i++) {
            Driver &d = drivers[i];
            std::wstring date = L"–";
            if (d.installed) {
                FILETIME ft = {(DWORD)d.installed, (DWORD)(d.installed >> 32)}, local; SYSTEMTIME t;
                FileTimeToLocalFileTime(&ft, &local); FileTimeToSystemTime(&local, &t);
                wchar_t b[32]; swprintf(b, 32, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); date = b;
            }
            LVITEMW it = {}; it.mask = LVIF_TEXT; it.iItem = (int)i; it.pszText = (LPWSTR)date.c_str();
            ListView_InsertItem(wDList, &it);
            ListView_SetItemText(wDList, (int)i, 1, (LPWSTR)d.cls.c_str());
            ListView_SetItemText(wDList, (int)i, 2, (LPWSTR)d.provider.c_str());
            ListView_SetItemText(wDList, (int)i, 3, (LPWSTR)d.original.c_str());
        }
        SetWindowTextW(wDStatus, !j->ok ? L"DISM nie podał listy sterowników." : L"Najnowsze na górze. Po nieudanej aktualizacji zacznij od tych z ostatnią datą.");
        delete j; return 0;
    }
    if (m == M_DRVDONE) {
        DrvJob *j = (DrvJob *)l;
        drvEnable(true);
        MessageBoxW(h, (trs(j->ok ? L"Sterownik usunięty. Uruchom komputer ponownie.\n\n" : L"Nie udało się usunąć.\n\n") + j->log).c_str(), L"Sterowniki", j->ok ? MB_ICONINFORMATION : MB_ICONERROR);
        delete j; loadDrivers(); return 0;
    }
    bool hit = false; LRESULT r = pageMsg(h, m, w, l, hit); return hit ? r : DefWindowProcW(h, m, w, l);
}

// ---------------- kopia plików ----------------
static HWND wBak, wBWin, wUser, wTarget, wBRun, wBLog;
static std::vector<std::wstring> users;
static std::vector<Target> targets;
struct BakJob { WinInstall w; std::wstring user, drive; };

static void bakEnable(bool on) { enable(on); for (HWND h : {wBWin, wUser, wTarget, wBRun}) EnableWindow(h, on); }
static void fillBackup() {
    SendMessageW(wUser, CB_RESETCONTENT, 0, 0); SendMessageW(wTarget, CB_RESETCONTENT, 0, 0);
    int i = selected(wBWin);
    if (i < 0 || i >= (int)wins.size()) return;
    users = userProfiles(wins[i]); targets = backupTargets(wins[i]);
    for (auto &u : users) SendMessageW(wUser, CB_ADDSTRING, 0, (LPARAM)u.c_str());
    for (auto &t : targets) SendMessageW(wTarget, CB_ADDSTRING, 0, (LPARAM)(L"Dysk " + t.root.substr(0, 2) + trs(L" – wolne ") + sizeText(t.free)).c_str());
    SendMessageW(wUser, CB_SETCURSEL, 0, 0);
}
static DWORD WINAPI bakThread(void *p) {
    BakJob *j = (BakJob *)p;
    bool ok = backupUser(j->w, j->user, j->drive, [](const std::wstring &t) { post(wBak, M_BLOG, t); });
    delete j;
    PostMessageW(wBak, M_BDONE, ok, 0);
    return 0;
}
static LRESULT CALLBACK bakProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static HWND t[4];
    if (m == WM_CREATE) {
        wBak = h; t[0] = label(L"System:", h); wBWin = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, h, C_BWIN);
        t[1] = label(L"Użytkownik:", h); wUser = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, h, C_USER);
        t[2] = label(L"Zapisz na:", h); wTarget = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, h, C_TARGET);
        t[3] = label(L"Kopiowane są Twoje pliki: pulpit, dokumenty, zdjęcia i reszta folderu użytkownika, bez ustawień programów. Na pendrive FAT32 nie zmieszczą się pliki większe niż 4 GB.", h);
        wBRun = button(L"Kopiuj", h, B_BRUN); wBLog = ctl(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, h, E_BLOG); return 0;
    }
    if (m == WM_SIZE) {
        int W = LOWORD(l), H = HIWORD(l), y = S(2); HWND c[] = {wBWin, wUser, wTarget};
        for (int i = 0; i < 3; i++) { put(t[i], 0, y + S(5), S(130), S(22)); put(c[i], S(136), y, W - S(136), S(220)); y += S(40); }
        put(t[3], 0, y + S(2), W, S(44)); y += S(52); put(wBRun, 0, y, wide(wBRun, 150), S(38)); y += S(48); put(wBLog, 0, y, W, max(S(40), H - y)); return 0;
    }
    if (m == WM_COMMAND) {
        if (LOWORD(w) == C_BWIN && HIWORD(w) == CBN_SELCHANGE && !busy) fillBackup();
        if (LOWORD(w) == B_BRUN && !busy) {
            int i = selected(wBWin), u = selected(wUser), t = selected(wTarget);
            if (i < 0 || u < 0 || t < 0 || u >= (int)users.size() || t >= (int)targets.size()) {
                MessageBoxW(h, L"Wybierz użytkownika i dysk docelowy. Gdy lista dysków jest pusta, podłącz dysk zewnętrzny i otwórz to okno ponownie.", L"Kopia plików", MB_ICONINFORMATION);
                return 0;
            }
            bakEnable(false);
            CloseHandle(CreateThread(NULL, 0, bakThread, new BakJob{wins[i], users[u], targets[t].root}, 0, NULL));
        }
        return 0;
    }
    if (m == M_BLOG) { auto *s = (std::wstring *)l; appendLog(wBLog, *s); delete s; return 0; }
    if (m == M_BDONE) { bakEnable(true); appendLog(wBLog, w ? L"Zakończono." : L"Zakończono z błędem."); return 0; }
    bool hit = false; LRESULT r = pageMsg(h, m, w, l, hit); return hit ? r : DefWindowProcW(h, m, w, l);
}

// ---------------- narzędzia Windows ----------------
struct Tool { const wchar_t *title, *text, *file, *args; };
static const Tool TOOLS[] = {
    {L"Przywracanie systemu", L"Cofa Windows do wcześniejszego dnia. Pliki zostają.", L"rstrui.exe", L""},
    {L"Historia problemów", L"Pokazuje dzień po dniu, co się zawieszało.", L"perfmon.exe", L"/rel"},
    {L"Historia aktualizacji", L"Lista zainstalowanych aktualizacji.", L"ms-settings:windowsupdate-history", L""},
    {L"Test pamięci RAM", L"Sprawdza pamięć po ponownym uruchomieniu.", L"mdsched.exe", L""},
    {L"Menedżer urządzeń", L"Sterowniki i urządzenia z wykrzyknikiem.", L"devmgmt.msc", L""},
    {L"Zarządzanie dyskami", L"Dyski, partycje i litery dysków.", L"diskmgmt.msc", L""},
    {L"Opcje zaawansowane", L"Restart do trybu awaryjnego i naprawy Windows.", L"shutdown.exe", L"/r /o /t 0"},
    {L"Wiersz polecenia", L"Dla zaawansowanych, z uprawnieniami administratora.", L"cmd.exe", L""},
};
static const int TOOL_COUNT = sizeof TOOLS / sizeof *TOOLS;
static LRESULT CALLBACK toolsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CREATE) { for (int i = 0; i < TOOL_COUNT; i++) button(TOOLS[i].title, h, B_TOOL + i); return 0; }
    if (m == WM_SIZE) { int W = LOWORD(l), n = W >= S(620) ? 2 : 1, cw = (W - (n - 1) * S(8)) / n; for (int i = 0; i < TOOL_COUNT; i++) put(GetDlgItem(h, B_TOOL + i), (i % n) * (cw + S(8)), i / n * S(74), cw, S(66)); return 0; }
    if (m == WM_COMMAND) {
        int i = LOWORD(w) - B_TOOL; if (i < 0 || i >= TOOL_COUNT) return 0;
        if (!lstrcmpW(TOOLS[i].file, L"shutdown.exe") && MessageBoxW(wMain, L"Komputer uruchomi się ponownie i pokaże opcje naprawy Windows. Zapisz otwarte pliki. Kontynuować?", L"Opcje zaawansowane", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return 0;
        if ((INT_PTR)ShellExecuteW(wMain, L"open", TOOLS[i].file, TOOLS[i].args, NULL, SW_SHOWNORMAL) <= 32) MessageBoxW(wMain, L"Tego narzędzia nie ma w tym systemie.", L"Narzędzia Windows", MB_ICONINFORMATION);
        return 0;
    }
    bool hit = false; LRESULT r = pageMsg(h, m, w, l, hit); return hit ? r : DefWindowProcW(h, m, w, l);
}
static LRESULT CALLBACK diagProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CREATE) {
        button(L"Diagnozuj", h, B_DIAG); button(L"Zapisz raport", h, B_REPORT); wSum = label(L"", h, big); wStatus = label(L"Diagnoza niczego nie zmienia.", h);
        wCards = CreateWindowExW(0, L"PakerCards", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)B_CARDS, inst, NULL); showSummary(); return 0;
    }
    if (m == WM_SIZE) {
        int W = LOWORD(l), H = HIWORD(l); HWND a = GetDlgItem(h, B_DIAG), b = GetDlgItem(h, B_REPORT); int wa = wide(a, 130), wb = wide(b, 130);
        put(a, W - wa, S(4), wa, S(38)); put(b, W - wa - S(8) - wb, S(4), wb, S(38)); int t = W - wa - wb - S(24); put(wSum, 0, 0, t, S(28)); put(wStatus, 0, S(28), t, S(20)); put(wCards, 0, S(58), W, max(S(40), H - S(58))); return 0;
    }
    if (m == WM_COMMAND) { if (LOWORD(w) == B_DIAG && !busy) startDiag(); if (LOWORD(w) == B_REPORT) saveReport(); return 0; }
    bool hit = false; LRESULT r = pageMsg(h, m, w, l, hit); return hit ? r : DefWindowProcW(h, m, w, l);
}

// ---------------- wspólny wygląd ----------------
struct Nav { const wchar_t *title, *cls; WNDPROC proc; };
static const Nav NAV[P_COUNT] = {{L"Diagnoza", L"PakerDiag", diagProc}, {L"Naprawy", L"PakerFix", fixProc}, {L"Kopia plików", L"PakerBak", bakProc}, {L"Sterowniki", L"PakerDrv", drvProc}, {L"Pendrive ratunkowy", L"PakerUsb", usbProc}, {L"Narzędzia Windows", L"PakerTools", toolsProc}};
static const wchar_t *ABOUT[A_COUNT] = {L"Sprawdza dysk i poprawia błędy w zapisie plików.", L"Naprawia zapas, z którego Windows odtwarza składniki. Potrzebny internet.", L"Przywraca uszkodzone pliki Windows.", L"Gdy komputer nie uruchamia Windows. Stare ustawienia są zapisywane.",
    L"Gdy aktualizacje nie chcą się pobrać albo zainstalować.", L"Gdy Windows loguje na profil tymczasowy.", L"Gdy Windows zawiesza się na aktualizacji. Tylko z pendrive'a ratunkowego.", L"Gdy kłopoty zaczęły się po aktualizacji."};
static void drawButton(const DRAWITEMSTRUCT *d) {
    int id = (int)d->CtlID; RECT r = d->rcItem; bool off = d->itemState & ODS_DISABLED, down = d->itemState & ODS_SELECTED, foc = (d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT);
    HDC p = d->hDC, dc = CreateCompatibleDC(p); HBITMAP bm = CreateCompatibleBitmap(p, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm), of = SelectObject(dc, font); SetBkMode(dc, TRANSPARENT);
    wchar_t t[300]; GetWindowTextW(d->hwndItem, t, 300); COLORREF back = id >= B_NAV && id < B_TOOL ? ui.side : ui.bg; uiFill(dc, r, back);
    auto say = [&](const wchar_t *s, RECT q, HFONT f, COLORREF c, UINT flags) { SelectObject(dc, f); SetTextColor(dc, off ? ui.dis : c); DrawTextW(dc, s, -1, &q, flags | DT_NOPREFIX); };
    if (id == B_GEAR) { uiRound(dc, r, r.bottom, back, foc ? ui.acc : ui.mut, back); uiGear(dc, r, ui.text, back); }
    else if (id >= B_NAV && id < B_NAV + P_COUNT + 2) {
        bool on = id - B_NAV == page; if (on || foc || down) uiRound(dc, r, S(9), on ? ui.acc : ui.panel, on ? ui.acc : foc ? ui.acc : ui.panel, back);
        COLORREF c = on ? ui.onAcc : ui.text; uiIcon(dc, {S(12), (r.bottom - S(20)) / 2, S(32), (r.bottom + S(20)) / 2}, id - B_NAV, off ? ui.dis : c, on ? ui.acc : (foc || down) ? ui.panel : back); say(t, {S(42), 0, r.right - S(6), r.bottom}, on ? bold : font, c, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    } else if ((id >= C_ACT && id < C_ACT + A_COUNT) || id == B_POINT) {
        bool on = id == B_POINT ? wantPoint && !off : chk[id - C_ACT]; if (id != B_POINT) uiRound(dc, r, S(10), ui.panel, on || foc ? ui.acc : ui.line, back);
        int cy = id == B_POINT ? r.bottom / 2 : S(20); RECT q = {S(12), cy - S(9), S(30), cy + S(9)}; uiCheck(dc, q, on, off ? ui.dis : on ? ui.acc : ui.mut, id == B_POINT ? back : ui.panel, ui.onAcc);
        if (id == B_POINT) { say(t, {S(38), 0, r.right, r.bottom}, font, foc ? ui.acc : ui.text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS); }
        else { say(t, {S(40), S(8), r.right - S(8), S(30)}, bold, ui.text, DT_SINGLELINE | DT_END_ELLIPSIS); say(trl(ABOUT[id - C_ACT]), {S(40), S(29), r.right - S(8), r.bottom - S(4)}, small_, ui.mut, DT_WORDBREAK | DT_END_ELLIPSIS); }
    } else if (id >= B_TOOL && id < B_TOOL + TOOL_COUNT) {
        uiRound(dc, r, S(10), down ? ui.line : ui.panel, foc ? ui.acc : ui.line, back); say(t, {S(16), S(12), r.right - S(12), S(34)}, bold, ui.text, DT_SINGLELINE | DT_END_ELLIPSIS); say(trl(TOOLS[id - B_TOOL].text), {S(16), S(35), r.right - S(12), r.bottom}, small_, ui.mut, DT_SINGLELINE | DT_END_ELLIPSIS);
    } else {
        bool pri = id == B_DIAG || id == B_RUN || id == B_BRUN || id == B_MAKE; uiRound(dc, r, S(9), off ? ui.panel : pri ? ui.acc : down ? ui.line : ui.panel, foc ? ui.text : pri && !off ? ui.acc : ui.line, back);
        say(t, r, bold, pri ? ui.onAcc : ui.text, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    }
    BitBlt(p, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, of); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
}
static LRESULT pageMsg(HWND h, UINT m, WPARAM w, LPARAM l, bool &hit) { // to samo na każdej zakładce: kolory i rysowanie przycisków
    hit = true;
    if (m == WM_DRAWITEM) { drawButton((const DRAWITEMSTRUCT *)l); return TRUE; }
    if (m == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); uiFill((HDC)w, r, ui.bg); return 1; }
    if (m == WM_CTLCOLORSTATIC || m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX || m == WM_CTLCOLORBTN) {
        bool field = m != WM_CTLCOLORSTATIC || (HWND)l == wLog || (HWND)l == wBLog; SetTextColor((HDC)w, (HWND)l == wStatus || (HWND)l == wDStatus ? ui.mut : ui.text); SetBkColor((HDC)w, field ? ui.panel : ui.bg); return (LRESULT)(field ? ui.bPanel : ui.bBg);
    }
    hit = false; return 0;
}

// ---------------- okno główne ----------------
static const int SIDE = 236, TOP = 66;
static void layout() {
    RECT r; GetClientRect(wMain, &r); int W = r.right, H = r.bottom; HWND ad = GetDlgItem(wMain, B_AD);          // baner na samym dole (nie ma go w środowisku ratunkowym)
    if (ad && (GetWindowLongW(ad, GWL_STYLE) & WS_VISIBLE)) { H -= S(46); put(ad, 0, H, W, S(46)); }
    put(GetDlgItem(wMain, B_GEAR), W - S(54), S(14), S(38), S(38)); int y = S(TOP + 12);
    for (int i = 0; i < P_COUNT + 2; i++) if (HWND n = GetDlgItem(wMain, B_NAV + i)) { put(n, S(10), y, S(SIDE - 20), S(40)); y += S(44); }
    for (HWND p : wPage) if (p) put(p, S(SIDE + 20), S(TOP + 18), max(S(100), W - S(SIDE + 40)), max(S(100), H - S(TOP + 34)));
}
static void showPage(int p) {
    if (p != page && busy) return;
    if (p != P_DIAG && p != P_TOOLS && p != P_USB && !loadInstalls()) return;
    int old = page; page = p; bool fresh = !wPage[p];
    if (fresh) { wPage[p] = CreateWindowExW(WS_EX_CONTROLPARENT, NAV[p].cls, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, wMain, NULL, inst, NULL); layout(); }
    for (int i = 0; i < P_COUNT; i++) if (wPage[i]) ShowWindow(wPage[i], i == p ? SW_SHOW : SW_HIDE);
    if (p == P_FIX) { if (fresh) fillInstalls(wWin); fixEnable(!busy); }
    if (fresh && p == P_COPY) { fillInstalls(wBWin); fillBackup(); }
    if (fresh && p == P_DRV) { fillInstalls(wDWin); if (!demo) loadDrivers(); }
    if (fresh && p == P_USB) { wimPath = demo ? L"demo" : findWinreWim(); refreshDisks(); }
    for (int i : {old, p}) InvalidateRect(GetDlgItem(wMain, B_NAV + i), NULL, FALSE);
}
static void build() { // także po zmianie języka albo motywu
    for (int i = 0; i < P_COUNT; i++) if (wPage[i]) { DestroyWindow(wPage[i]); wPage[i] = NULL; }
    for (HWND c = GetWindow(wMain, GW_CHILD); c;) { HWND n = GetWindow(c, GW_HWNDNEXT); DestroyWindow(c); c = n; }
    wWin = wRun = wLog = wCombo = wConfirm = wMake = wRefresh = wDList = wDWin = wDRemove = wBWin = wUser = wTarget = wBRun = wBLog = wCards = wSum = wStatus = wDStatus = wUsbStatus = NULL;
    uiTheme(wMain); button(L"Ustawienia", wMain, B_GEAR);
    for (int i = 0; i < P_COUNT; i++) if (!pe || (i != P_USB && i != P_TOOLS)) button(NAV[i].title, wMain, B_NAV + i);
    if (pe) { button(L"Wiersz polecenia", wMain, B_NAV + P_COUNT); button(L"Restart", wMain, B_NAV + P_COUNT + 1); }
    else { ctl(L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, wMain, B_AD); if (!adReload()) ShowWindow(GetDlgItem(wMain, B_AD), SW_HIDE); }
    int p = page; page = P_DIAG; showPage(P_DIAG); if (p != P_DIAG) showPage(p); layout(); RedrawWindow(wMain, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
// Aktualizacja otwartego programu (wznow.h): wracają strona i wynik diagnozy. Trwająca praca albo pytanie na ekranie = odmowa.
static bool saveWork() {
    if (busy || uiDialog() || !IsWindowEnabled(wMain) || GetLastActivePopup(wMain) != wMain) return false;
    std::vector<std::wstring> rows = {std::to_wstring(page)};
    for (auto &f : findings) for (auto &x : {std::to_wstring(f.level), f.area, f.text, f.hint}) rows.push_back(x);
    return wznow::save(rows);
}
static int loadWork() { // zwraca stronę do pokazania
    auto r = wznow::load(); if (r.empty()) return P_DIAG;
    for (size_t i = 1; i + 3 < r.size(); i += 4) findings.push_back({(Level)max(0, min(3, _wtoi(r[i].c_str()))), r[i + 1], r[i + 2], r[i + 3]});
    return max(0, min(P_COUNT - 1, _wtoi(r[0].c_str())));
}
static LRESULT CALLBACK mainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: if (wPage[P_DIAG]) layout(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_DRAWITEM: if (w == B_AD) adDraw((const DRAWITEMSTRUCT *)l, font, dpi, ui.panel, ui.line, ui.text, ui.mut, trl(L"Zobacz")); else drawButton((const DRAWITEMSTRUCT *)l); return TRUE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); uiFill(dc, {0, 0, r.right, S(TOP)}, ui.side); uiFill(dc, {0, S(TOP), S(SIDE), r.bottom}, ui.side); uiFill(dc, {S(SIDE), S(TOP), r.right, r.bottom}, ui.bg); uiFill(dc, {0, S(TOP), r.right, S(TOP) + 1}, ui.line); uiFill(dc, {S(SIDE), S(TOP), S(SIDE) + 1, r.bottom}, ui.line);
        static HICON ic = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, S(42), S(42), 0); DrawIconEx(dc, S(14), S(12), ic, S(42), S(42), 0, NULL, DI_NORMAL);
        SetBkMode(dc, TRANSPARENT); HGDIOBJ o = SelectObject(dc, big); SetTextColor(dc, ui.text); RECT t = {S(68), S(9), r.right - S(70), S(38)}; DrawTextW(dc, trl(L"Naprawa systemu by Paker"), -1, &t, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        SelectObject(dc, font); SetTextColor(dc, ui.mut); t = {S(68), S(36), r.right - S(70), S(58)}; DrawTextW(dc, (trs(L"znajdzie i naprawi, co dolega Windows") + L"  ·  " VERSION).c_str(), -1, &t, DT_SINGLELINE | DT_END_ELLIPSIS); SelectObject(dc, o); EndPaint(h, &ps); return 0;
    }
    case M_AD: { HWND ad = GetDlgItem(h, B_AD); if (ad) { ShowWindow(ad, adReload() ? SW_SHOW : SW_HIDE); layout(); InvalidateRect(ad, NULL, TRUE); } return 0; } // pobrano świeżą listę banerów
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize = {S(860), S(620)}; return 0;
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (id == B_AD) adOpen(h);
        else if (id == B_GEAR && !busy) uiSettings(h, dpi, font, bold, M_REBUILD, L"https://pakersoft.com/feedback/index.html#app=system-repair&platform=Windows&version=" VERSION);
        else if (id == B_NAV + P_COUNT) ShellExecuteW(h, L"open", L"cmd.exe", NULL, NULL, SW_SHOWNORMAL);
        else if (id == B_NAV + P_COUNT + 1) { if (!busy && MessageBoxW(h, L"Uruchomić komputer ponownie?", L"Restart", MB_YESNO | MB_ICONQUESTION) == IDYES) DestroyWindow(h); }
        else if (id >= B_NAV && id < B_NAV + P_COUNT) showPage(id - B_NAV);
        return 0;
    }
    case M_REBUILD: SetWindowTextW(h, L"Naprawa systemu by Paker"); build(); return 0;
    case WM_SETTINGCHANGE: if (!busy && uiSystemThemeChanged()) build(); return 0;
    case M_STEP: { auto *s = (std::wstring *)l; SetWindowTextW(wStatus, s->c_str()); delete s; return 0; }
    case M_DIAG: { auto *r = (std::vector<Finding> *)l; findings = *r; delete r; enable(true); showSummary(); InvalidateRect(wCards, NULL, TRUE); return 0; }
    case WM_CLOSE: if (busy) { MessageBoxW(h, L"Trwa praca. Zamknij program, gdy się skończy.", L"System Repair", MB_ICONINFORMATION); return 0; } DestroyWindow(h); return 0;
    case WM_TIMER: if (w == wznow::TIMER) { std::wstring q = wznow::asked(); if (!q.empty()) { bool ok = saveWork(); wznow::answer(q); if (ok) DestroyWindow(h); } return 0; } break;
    case WM_DESTROY: wznow::stop(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// Nowy wygląd kontrolek, jeśli system go ma (w okrojonym WinRE może go nie być – wtedy klasyczny).
static void visualStyles() {
    wchar_t dir[MAX_PATH]; GetSystemDirectoryW(dir, MAX_PATH);
    ACTCTXW a = {sizeof a, ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID,
                 L"shell32.dll", 0, 0, dir, MAKEINTRESOURCEW(124), NULL, NULL};
    HANDLE c = CreateActCtxW(&a); ULONG_PTR cookie;
    if (c != INVALID_HANDLE_VALUE) ActivateActCtx(c, &cookie);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
    inst = hi;
    int argc = 0; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    // SystemRepair.exe /report plik.txt – sama diagnoza, bez okna.
    if (argc == 3 && lower(argv[1]) == L"/report")
        return writeUtf8(argv[2], reportText(diagnose([](const std::wstring &) {}), now())) ? 0 : 1;
    if (argc == 4 && lower(argv[1]) == L"/mediatest") {
        std::wstring e = testMedia(argv[2], argv[3], [](const std::wstring &) {});
        writeUtf8(std::wstring(argv[3]) + L"\\wynik.txt", e.empty() ? L"OK" : e);
        return e.empty() ? 0 : 1;
    }
    // SystemRepair.exe /repair <akcja> <litera:> <log.txt> – jedna naprawa bez okna.
    if (argc == 5 && lower(argv[1]) == L"/repair") {
        std::wstring log, why;
        auto add = [&](const std::wstring &s) { log += s + L"\r\n"; };
        bool ok = false;
        for (auto &w : installs()) {
            if (lower(w.root.substr(0, 2)) != lower(argv[3])) continue;
            for (int a = 0; a < A_COUNT; a++) {
                if (lower(argv[2]) != ACTIONS[a].cli) continue;
                std::wstring plan = planAction((Action)a, w, why);
                if (plan.empty()) add(why); else { add(plan); ok = runAction((Action)a, w, plan, add); }
            }
        }
        writeUtf8(argv[4], log.empty() ? L"Nie ma takiego systemu lub akcji." : log);
        return ok ? 0 : 1;
    }
    // SystemRepair.exe /backup <system:> <użytkownik> <dysk:> <log.txt> oraz /drivers <system:> <lista.txt>
    if ((argc == 6 && lower(argv[1]) == L"/backup") || (argc == 4 && lower(argv[1]) == L"/drivers")) {
        std::wstring log;
        auto add = [&](const std::wstring &s) { log += s + L"\r\n"; };
        bool ok = false;
        for (auto &w : installs()) {
            if (lower(w.root.substr(0, 2)) != lower(argv[2])) continue;
            if (argc == 6) ok = backupUser(w, argv[3], std::wstring(argv[4]) + L"\\", add);
            else {
                std::vector<Driver> list;
                ok = listDrivers(w, list);
                for (auto &d : list) add(d.published + L" | " + d.cls + L" | " + d.provider + L" | " + d.original + (driverProtected(d) ? L" | chroniony" : L""));
                add(L"Razem: " + std::to_wstring(list.size()));
            }
        }
        writeUtf8(argv[argc - 1], log);
        return ok ? 0 : 1;
    }
    // jedno okno, żeby prośba o zamknięcie dotyczyła całego programu
    if (HWND other = GetEnvironmentVariableW(L"PAKER_DEMO", NULL, 0) ? NULL : FindWindowW(L"PakerRepair", NULL)) { if (IsIconic(other)) ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); return 0; }
    visualStyles();
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES}; InitCommonControlsEx(&ic);
    HDC dc = GetDC(NULL); dpi = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(NULL, dc);
    pe = inWinPE();
    demo = GetEnvironmentVariableW(L"PAKER_DEMO", NULL, 0) != 0;
    auto mk = [](int size, int weight) { return CreateFontW(-S(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); };
    font = mk(14, FW_NORMAL); bold = mk(14, FW_SEMIBOLD); big = mk(20, FW_SEMIBOLD); small_ = mk(12, FW_NORMAL);
    WNDCLASSW wc = {}; wc.hInstance = hi; wc.hCursor = LoadCursorW(NULL, IDC_ARROW); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.lpfnWndProc = mainProc; wc.lpszClassName = L"PakerRepair"; RegisterClassW(&wc); wc.lpfnWndProc = cardsProc; wc.lpszClassName = L"PakerCards"; RegisterClassW(&wc);
    for (auto &n : NAV) { wc.lpfnWndProc = n.proc; wc.lpszClassName = n.cls; RegisterClassW(&wc); }
    RECT wr = {0, 0, S(1040), S(700)}, area; SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0); int ww = min(wr.right, area.right - area.left), wh = min(wr.bottom, area.bottom - area.top);
    if (demo) findings = {{BAD, L"Rozruch", L"Wpisy BCD wskazujące nieistniejącą partycję: 1.", L"Typowe po klonowaniu dysku lub zmianie partycji – odbuduj rozruch (bcdboot)."},
                    {WARN, L"Aktualizacje", L"C: magazyn składników uszkodzony, da się naprawić.", L"DISM /RestoreHealth."},
                    {INFO, L"System", L"Tryb rozruchu: UEFI, Secure Boot włączony.", L""},
                    {OK, L"Rozruch", L"Partycja EFI na dysku 0: pliki rozruchowe są na miejscu.", L""},
                    {OK, L"Aktualizacje", L"Usługi aktualizacji nie są wyłączone.", L""}};
    wMain = CreateWindowExW(WS_EX_CONTROLPARENT, L"PakerRepair", trl(L"Naprawa systemu by Paker"), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, area.left + (area.right - area.left - ww) / 2, area.top + (area.bottom - area.top - wh) / 2, ww, wh, NULL, NULL, hi, NULL);
    if (!pe && !demo) wznow::listen(wMain);
    int back = loadWork(); build(); if (back != P_DIAG) showPage(back); if (!findings.empty()) showSummary();
    if (!pe) adStart(wMain, M_AD);
    wchar_t start[8]; if (demo && GetEnvironmentVariableW(L"PAKER_PAGE", start, 8)) showPage(max(0, min(P_COUNT - 1, _wtoi(start))));
    ShowWindow(wMain, pe ? SW_MAXIMIZE : show);
    if (demo && GetEnvironmentVariableW(L"PAKER_SETTINGS", start, 8)) PostMessageW(wMain, WM_COMMAND, B_GEAR, 0);
    if (!pe && !demo) { std::string v; for (const wchar_t *c = VERSION; *c; c++) v += (char)*c; paker_wersja::check(trl(L"Naprawa systemu by Paker"), "system-repair", v.c_str(), langCode); } // „Aktualizuj / Pomiń”
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        HWND top = uiDialog() ? uiDialog() : wMain;
        if (!IsDialogMessageW(top, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return 0;
}
