// System Repair by Paker – okno programu (czysty Win32: ten sam plik działa w Windows i w WinRE).
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include "sys.h"
#include "ad.h"
#include "i18n.h"
#include "assistant.h"

// Tłumaczenie tekstów interfejsu (język systemu, w razie braku angielski).
static inline int msgTr(HWND h, const wchar_t *t, const wchar_t *c, UINT f) { return ::MessageBoxW(h, trs(t).c_str(), trs(c).c_str(), f); }
static inline BOOL setTextTr(HWND h, const wchar_t *t) { return ::SetWindowTextW(h, trs(t).c_str()); }
#define MessageBoxW msgTr
#define SetWindowTextW setTextTr

#define VERSION L"0.3.6"
enum { B_DIAG = 100, B_REPORT, B_USB, B_FEEDBACK, B_SITE, B_CMD, B_REBOOT, L_LIST, C_DISK, E_CONFIRM, B_MAKE, B_REFRESH, B_FIX, C_WIN, B_RUN, E_LOG, B_COPY, B_DRV, C_DWIN, L_DRV, B_DREMOVE, C_BWIN, C_USER, C_TARGET, B_BRUN, E_BLOG, B_AD, B_ASSISTANT, C_ACT = 200 };
enum { M_STEP = WM_APP + 1, M_DIAG, M_USB, M_FIXLOG, M_FIXPLAN, M_FIXDONE, M_DRVLIST, M_DRVDONE, M_BLOG, M_BDONE, M_AD };

static HINSTANCE inst;
static HWND wMain, wList, wStatus, wHint, wUsb, wCombo, wConfirm, wUsbStatus, wMake, wRefresh;
static HWND wFix, wWin, wLog, wRun, wAct[A_COUNT];
static std::vector<WinInstall> wins;
static std::wstring fixLog;
static HFONT font;
static std::vector<Finding> findings;
static bool assistantComplete = false;
static std::wstring assistantTime;
static HWND wAssistant = NULL;
static std::vector<UsbDisk> disks;
static std::wstring wimPath;
static bool busy = false, pe = false, demo = false;
static int dpi = 96;
static int S(int v) { return MulDiv(v, dpi, 96); }

static HWND ctl(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, HWND parent, int id) {
    HWND c = CreateWindowExW(0, cls, trl(text), WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), parent, (HMENU)(INT_PTR)id, inst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}
static std::wstring now() {
    SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64];
    swprintf(b, 64, L"%04d-%02d-%02d %02d:%02d, wersja " VERSION, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    return b;
}
static void post(HWND to, UINT m, const std::wstring &s) { PostMessageW(to, m, 0, (LPARAM) new std::wstring(s)); }
static void enable(bool on) {
    busy = !on;
    for (int id : {B_DIAG, B_REPORT, B_USB, B_FIX, B_COPY, B_DRV, B_REBOOT, B_ASSISTANT}) EnableWindow(GetDlgItem(wMain, id), on);
    if (wUsb) for (HWND h : {wCombo, wConfirm, wMake, wRefresh}) EnableWindow(h, on);
}

static DWORD WINAPI diagThread(void *) {
    auto *r = new std::vector<Finding>(diagnose([](const std::wstring &s) { post(wMain, M_STEP, s); }));
    PostMessageW(wMain, M_DIAG, 0, (LPARAM)r);
    return 0;
}
static void fill() {
    static const wchar_t *names[] = {L"OK", L"Info", L"Uwaga", L"Błąd"};
    ListView_DeleteAllItems(wList);
    for (size_t i = 0; i < findings.size(); i++) {
        LVITEMW it = {}; it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = (int)i; it.lParam = findings[i].level;
        it.pszText = (LPWSTR)trl(names[findings[i].level]);
        ListView_InsertItem(wList, &it);
        ListView_SetItemText(wList, (int)i, 1, (LPWSTR)trl(findings[i].area.c_str()));
        { static std::wstring tt; tt = trs(findings[i].text); ListView_SetItemText(wList, (int)i, 2, (LPWSTR)tt.c_str()); }
    }
}
static void startDiag() {
    assistantComplete = false; assistantTime.clear();
    findings.clear(); ListView_DeleteAllItems(wList); SetWindowTextW(wHint, L"");
    enable(false);
    SetWindowTextW(wStatus, L"Sprawdzam…");
    CloseHandle(CreateThread(NULL, 0, diagThread, NULL, 0, NULL));
}

static void saveReport() {
    if (findings.empty()) { MessageBoxW(wMain, L"Najpierw zrób diagnozę.", L"Raport", MB_ICONINFORMATION); return; }
    std::wstring text = reportText(findings, now());
    if (pe) {
        std::wstring p = saveToRescueStick(text);
        MessageBoxW(wMain, p.empty() ? L"Nie znalazłem pendrive'a ratunkowego." : (L"Zapisano: " + p).c_str(), L"Raport", MB_ICONINFORMATION);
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
    if (i < 0 || i >= (int)disks.size()) { MessageBoxW(wUsb, L"Wybierz pendrive z listy.", L"Pendrive", MB_ICONINFORMATION); return; }
    if (!usbAllowed(disks[i], why)) { MessageBoxW(wUsb, (L"Tego dysku nie skasuję: " + why + L".").c_str(), L"Pendrive", MB_ICONWARNING); return; }
    wchar_t c[16]; GetWindowTextW(wConfirm, c, 16);
    if (lower(c) != L"tak") { MessageBoxW(wUsb, L"Wpisz TAK, żeby potwierdzić skasowanie pendrive'a.", L"Pendrive", MB_ICONINFORMATION); return; }
    if (wimPath.empty()) {
        wchar_t file[MAX_PATH] = L"";
        OPENFILENAMEW o = {}; o.lStructSize = sizeof o; o.hwndOwner = wUsb; o.lpstrFilter = L"Obraz WinRE/WinPE (*.wim)\0*.wim\0";
        o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.Flags = OFN_FILEMUSTEXIST;
        o.lpstrTitle = L"Nie znalazłem Winre.wim – wskaż go (albo boot.wim z instalatora Windows)";
        if (!GetOpenFileNameW(&o)) return;
        wimPath = file;
    }
    const auto &d = disks[i];
    std::wstring confirm = L"Cała zawartość dysku " + std::to_wstring(d.number) + L": " + d.name +
        L" (" + sizeText(d.size) + L"), numer seryjny " + d.serial + L", zostanie skasowana. Czy na pewno?";
    if (MessageBoxW(wUsb, confirm.c_str(), L"Potwierdź wybrany nośnik", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    enable(false);
    CloseHandle(CreateThread(NULL, 0, usbThread, new Job{disks[i], wimPath}, 0, NULL));
}

static LRESULT CALLBACK usbProc(HWND h, UINT m, WPARAM w, LPARAM l) {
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
    if (m == WM_CLOSE) { if (busy) return 0; DestroyWindow(h); return 0; }
    if (m == WM_DESTROY) { wUsb = NULL; EnableWindow(wMain, TRUE); SetForegroundWindow(wMain); return 0; }
    if (m == WM_CTLCOLORSTATIC) { SetBkMode((HDC)w, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE); }
    return DefWindowProcW(h, m, w, l);
}
static void openUsb() {
    if (wUsb || busy) return;
    wimPath = demo ? L"demo" : findWinreWim();
    RECT r = {0, 0, S(540), S(250)}; AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
    RECT o; GetWindowRect(wMain, &o);
    wUsb = CreateWindowExW(WS_EX_DLGMODALFRAME, L"PakerUsb", L"Pendrive ratunkowy", WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                           o.left + S(120), o.top + S(100), r.right - r.left, r.bottom - r.top, wMain, NULL, inst, NULL);
    ctl(L"STATIC", L"Pendrive zostanie w całości skasowany. Potem można z niego uruchomić komputer, którego Windows nie startuje (tryb UEFI). Obraz ratunkowy pochodzi z tego komputera.", 0, 16, 14, 508, 56, wUsb, 0);
    wCombo = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 16, 80, 400, 200, wUsb, C_DISK);
    wRefresh = ctl(L"BUTTON", L"Odśwież", 0, 426, 79, 98, 28, wUsb, B_REFRESH);
    ctl(L"STATIC", L"Wpisz TAK, żeby potwierdzić:", 0, 16, 124, 200, 22, wUsb, 0);
    wConfirm = ctl(L"EDIT", L"", WS_BORDER, 222, 121, 90, 24, wUsb, E_CONFIRM);
    wUsbStatus = ctl(L"STATIC", L"", 0, 16, 160, 508, 36, wUsb, 0);
    wMake = ctl(L"BUTTON", L"Utwórz pendrive", 0, 374, 206, 150, 30, wUsb, B_MAKE);
    EnableWindow(wMain, FALSE);
    refreshDisks();
}

// ---------------- okno napraw ----------------
struct Fix { WinInstall w; std::vector<std::pair<Action, std::wstring>> steps; std::wstring skipped; };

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
    for (auto &s : f->steps) {
        post(wFix, M_FIXLOG, L"▶ " + std::wstring(ACTIONS[s.first].title) + L"… (to może potrwać)");
        bool ok = runAction(s.first, f->w, s.second, [](const std::wstring &t) { post(wFix, M_FIXLOG, t); });
        failed += !ok;
        post(wFix, M_FIXLOG, ok ? L"✔ gotowe" : L"✖ nie udało się");
    }
    delete f;
    PostMessageW(wFix, M_FIXDONE, failed, 0);
    return 0;
}
static void fixEnable(bool on) {
    enable(on);
    for (HWND h : {wWin, wRun}) EnableWindow(h, on);
    int i = (int)SendMessageW(wWin, CB_GETCURSEL, 0, 0);
    bool online = i >= 0 && i < (int)wins.size() && wins[i].online;
    for (int a = 0; a < A_COUNT; a++) {
        bool can = i >= 0 && (online ? ACTIONS[a].online : ACTIONS[a].offline);
        EnableWindow(wAct[a], on && can);
        if (!can) SendMessageW(wAct[a], BM_SETCHECK, BST_UNCHECKED, 0);
    }
}
static void startFix() {
    int i = (int)SendMessageW(wWin, CB_GETCURSEL, 0, 0);
    if (i < 0 || i >= (int)wins.size()) return;
    Fix *f = new Fix{wins[i], {}, L""};
    for (int a = 0; a < A_COUNT; a++)
        if (SendMessageW(wAct[a], BM_GETCHECK, 0, 0) == BST_CHECKED) f->steps.push_back({(Action)a, L""});
    if (f->steps.empty()) { MessageBoxW(wFix, L"Zaznacz przynajmniej jedną naprawę.", L"Naprawy", MB_ICONINFORMATION); delete f; return; }
    fixEnable(false);
    addLog(L"Przygotowuję…");
    CloseHandle(CreateThread(NULL, 0, planThread, f, 0, NULL));
}
static void confirmFix(Fix *f) {
    if (!f->skipped.empty()) addLog(L"Pominięte:\r\n" + f->skipped);
    if (f->steps.empty()) { delete f; fixEnable(true); return; }
    std::wstring q = L"System: " + f->w.name + L"\n\nZostanie wykonane:\n";
    for (auto &s : f->steps)
        q += L"• " + std::wstring(ACTIONS[s.first].title) + (s.first == A_UNINSTALL ? L":\n   " + s.second : L"") + L"\n";
    q += L"\nTe operacje zmieniają system. Miej kopię ważnych danych, a przy zaszyfrowanym dysku – klucz BitLocker.\n\nKontynuować?";
    if (MessageBoxW(wFix, q.c_str(), L"Naprawy", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        addLog(L"Anulowano – nic nie zmieniono."); delete f; fixEnable(true); return;
    }
    addLog(f->w.name + L", " + now());
    CloseHandle(CreateThread(NULL, 0, fixThread, f, 0, NULL));
}
static LRESULT CALLBACK fixProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COMMAND) {
        if (LOWORD(w) == B_RUN && !busy) startFix();
        if (LOWORD(w) == C_WIN && HIWORD(w) == CBN_SELCHANGE) fixEnable(true);
        return 0;
    }
    if (m == M_FIXLOG) { auto *s = (std::wstring *)l; addLog(*s); delete s; return 0; }
    if (m == M_FIXPLAN) { confirmFix((Fix *)l); return 0; }
    if (m == M_FIXDONE) {
        addLog(w ? L"Zakończono, nieudane kroki: " + std::to_wstring(w) + L"." : L"Zakończono. Uruchom komputer ponownie i zrób diagnozę.");
        if (pe) saveToRescueStick(fixLog);
        fixEnable(true);
        return 0;
    }
    if (m == WM_CLOSE) { if (!busy) DestroyWindow(h); return 0; }
    if (m == WM_DESTROY) { wFix = NULL; EnableWindow(wMain, TRUE); SetForegroundWindow(wMain); return 0; }
    if (m == WM_CTLCOLORSTATIC && (HWND)l != wLog) { SetBkMode((HDC)w, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE); }
    return DefWindowProcW(h, m, w, l);
}
static void openFix() {
    if (wFix || busy) return;
    wins = demo ? std::vector<WinInstall>{{L"C:\\", L"Windows 11 (kompilacja 26100) na C:", 0, true}} : installs();
    if (wins.empty()) { MessageBoxW(wMain, L"Nie widzę żadnej instalacji Windows (sprawdź BitLocker i sterowniki dysku).", L"Naprawy", MB_ICONWARNING); return; }
    RECT r = {0, 0, S(640), S(564)}; AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
    RECT o; GetWindowRect(wMain, &o);
    wFix = CreateWindowExW(WS_EX_DLGMODALFRAME, L"PakerFix", L"Naprawy", WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                           o.left + S(100), o.top + S(20), r.right - r.left, r.bottom - r.top, wMain, NULL, inst, NULL);
    wWin = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 16, 14, 608, 200, wFix, C_WIN);
    for (auto &x : wins) SendMessageW(wWin, CB_ADDSTRING, 0, (LPARAM)(x.name + (x.online ? L" (uruchomiony)" : L"")).c_str());
    SendMessageW(wWin, CB_SETCURSEL, 0, 0);
    for (int a = 0; a < A_COUNT; a++)
        wAct[a] = ctl(L"BUTTON", ACTIONS[a].title, BS_AUTOCHECKBOX, 16, 52 + a * 26, 600, 24, wFix, C_ACT + a);
    wRun = ctl(L"BUTTON", L"Wykonaj zaznaczone", 0, 16, 266, 180, 30, wFix, B_RUN);
    wLog = ctl(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER, 16, 306, 608, 244, wFix, E_LOG);
    fixLog.clear();
    EnableWindow(wMain, FALSE);
    fixEnable(true);
}

// ---------------- wspólne dla okien narzędzi ----------------
static HWND toolWindow(const wchar_t *cls, const wchar_t *title, int width, int height) {
    RECT r = {0, 0, S(width), S(height)}; AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
    RECT o; GetWindowRect(wMain, &o);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, cls, trl(title), WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                             o.left + S(80), o.top + S(30), r.right - r.left, r.bottom - r.top, wMain, NULL, inst, NULL);
    EnableWindow(wMain, FALSE);
    return h;
}
static void closeTool(HWND &h) { h = NULL; EnableWindow(wMain, TRUE); SetForegroundWindow(wMain); }
static void appendLog(HWND edit, const std::wstring &s) {
    std::wstring t = s;
    while (!t.empty() && (t.back() == L'\n' || t.back() == L'\r')) t.pop_back();
    t += L"\r\n";
    int n = GetWindowTextLengthW(edit);
    SendMessageW(edit, EM_SETSEL, n, n);
    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)t.c_str());
}
static bool loadInstalls() {
    wins = demo ? std::vector<WinInstall>{{L"C:\\", L"Windows 11 (kompilacja 26100) na C:", 0, true}} : installs();
    if (wins.empty()) MessageBoxW(wMain, L"Nie widzę żadnej instalacji Windows (sprawdź BitLocker i sterowniki dysku).", L"System Repair", MB_ICONWARNING);
    return !wins.empty();
}
static void fillInstalls(HWND combo) {
    for (auto &x : wins) SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)(x.name + (x.online ? L" (uruchomiony)" : L"")).c_str());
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
    if (d < 0 || d >= (int)drivers.size() || i < 0) { MessageBoxW(wDrv, L"Zaznacz sterownik na liście.", L"Sterowniki", MB_ICONINFORMATION); return; }
    Driver &x = drivers[d];
    if (driverProtected(x)) { MessageBoxW(wDrv, L"To sterownik potrzebny do startu systemu – nie usunę go.", L"Sterowniki", MB_ICONWARNING); return; }
    std::wstring q = L"Usunąć sterownik?\n\n" + x.provider + L" – " + x.cls + L"\n" + x.original + L" (" + x.published + L"), wersja " + x.version +
                     L"\n\nUrządzenie może przestać działać, dopóki nie zainstalujesz innej wersji sterownika.";
    if (MessageBoxW(wDrv, q.c_str(), L"Sterowniki", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    drvEnable(false);
    SetWindowTextW(wDStatus, L"Usuwam…");
    CloseHandle(CreateThread(NULL, 0, drvRemoveThread, new DrvJob{wins[i], {x}, false, L""}, 0, NULL));
}
static LRESULT CALLBACK drvProc(HWND h, UINT m, WPARAM w, LPARAM l) {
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
        MessageBoxW(h, ((j->ok ? L"Sterownik usunięty. Uruchom komputer ponownie.\n\n" : L"Nie udało się usunąć.\n\n") + j->log).c_str(), L"Sterowniki", j->ok ? MB_ICONINFORMATION : MB_ICONERROR);
        delete j; loadDrivers(); return 0;
    }
    if (m == WM_CLOSE) { if (!busy) DestroyWindow(h); return 0; }
    if (m == WM_DESTROY) { closeTool(wDrv); return 0; }
    if (m == WM_CTLCOLORSTATIC) { SetBkMode((HDC)w, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE); }
    return DefWindowProcW(h, m, w, l);
}
static void openDrivers() {
    if (wDrv || busy || !loadInstalls()) return;
    wDrv = toolWindow(L"PakerDrv", L"Sterowniki dodane do systemu", 700, 480);
    wDWin = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 16, 14, 668, 200, wDrv, C_DWIN);
    fillInstalls(wDWin);
    wDList = ctl(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER, 16, 50, 668, 340, wDrv, L_DRV);
    ListView_SetExtendedListViewStyle(wDList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const wchar_t *cols[] = {L"Dodany", L"Rodzaj", L"Producent", L"Plik"};
    const int widths[] = {100, 130, 220, 190};
    for (int i = 0; i < 4; i++) {
        LVCOLUMNW c = {}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)trl(cols[i]); c.cx = S(widths[i]);
        ListView_InsertColumn(wDList, i, &c);
    }
    wDStatus = ctl(L"STATIC", L"", 0, 16, 398, 668, 34, wDrv, 0);
    wDRemove = ctl(L"BUTTON", L"Usuń zaznaczony…", 0, 504, 438, 180, 30, wDrv, B_DREMOVE);
    if (!demo) loadDrivers();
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
    for (auto &t : targets) SendMessageW(wTarget, CB_ADDSTRING, 0, (LPARAM)(L"Dysk " + t.root.substr(0, 2) + L" – wolne " + sizeText(t.free)).c_str());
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
    if (m == WM_CLOSE) { if (!busy) DestroyWindow(h); return 0; }
    if (m == WM_DESTROY) { closeTool(wBak); return 0; }
    if (m == WM_CTLCOLORSTATIC && (HWND)l != wBLog) { SetBkMode((HDC)w, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE); }
    return DefWindowProcW(h, m, w, l);
}
static void openBackup() {
    if (wBak || busy || !loadInstalls()) return;
    wBak = toolWindow(L"PakerBak", L"Kopia plików użytkownika", 600, 420);
    ctl(L"STATIC", L"System:", 0, 16, 18, 110, 22, wBak, 0);
    wBWin = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 130, 14, 454, 200, wBak, C_BWIN);
    ctl(L"STATIC", L"Użytkownik:", 0, 16, 54, 110, 22, wBak, 0);
    wUser = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 130, 50, 454, 200, wBak, C_USER);
    ctl(L"STATIC", L"Zapisz na:", 0, 16, 90, 110, 22, wBak, 0);
    wTarget = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 130, 86, 454, 200, wBak, C_TARGET);
    ctl(L"STATIC", L"Kopiowany jest folder użytkownika bez AppData. Na pendrive FAT32 nie zmieszczą się pliki większe niż 4 GB.", 0, 16, 122, 568, 40, wBak, 0);
    wBRun = ctl(L"BUTTON", L"Kopiuj", 0, 16, 168, 140, 30, wBak, B_BRUN);
    wBLog = ctl(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER, 16, 208, 568, 196, wBak, E_BLOG);
    fillInstalls(wBWin);
    fillBackup();
}

static LRESULT CALLBACK assistantProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(w) == IDCANCEL)) { DestroyWindow(h); return 0; }
    if (m == WM_DESTROY) { closeTool(wAssistant); return 0; }
    return DefWindowProcW(h, m, w, l);
}
static void openAssistant() {
    if (busy || wAssistant) return;
    auto summary = summarizeDiagnosis(findings, assistantComplete, demo);
    std::wstring out = trs(L"Lokalny doradca tekstowy. Nie wykonuje napraw ani nowych skanów.") + L"\r\n\r\n";
    if (summary.demo) out += trs(L"Dane demonstracyjne – to nie jest stan komputera.") + L"\r\n\r\n";
    if (!summary.available) out += trs(L"Najpierw zrób diagnozę.");
    else {
        out += trs(L"Wyniki ostatniej diagnozy:") + L" " + assistantTime + L"\r\n";
        out += trs(L"Błąd") + L": " + std::to_wstring(summary.error) + L"    " +
               trs(L"Uwaga") + L": " + std::to_wstring(summary.warning) + L"    " +
               trs(L"Info") + L": " + std::to_wstring(summary.info) + L"    " +
               trs(L"OK") + L": " + std::to_wstring(summary.ok) + L"\r\n\r\n";
        if (summary.priority.empty()) out += trs(L"W dostępnych wynikach nie ma ostrzeżeń ani błędów. To nie jest pełna ocena stanu systemu.") + L"\r\n";
        else for (auto i : summary.priority) {
            const auto& f = findings[i];
            out += L"[" + trs(f.level == BAD ? L"Błąd" : L"Uwaga") + L"] " + trs(f.area) + L" — " + trs(f.text) + L"\r\n";
            if (!f.hint.empty()) out += trs(f.hint) + L"\r\n";
            out += L"\r\n";
        }
        if (summary.error + summary.warning > summary.priority.size()) out += trs(L"Pozostałe wyniki są w głównym oknie diagnozy.") + L"\r\n";
        out += L"\r\n" + trs(L"Sprawdź wyniki i wykonaj kopię danych przed naprawą. Po zmianach uruchom diagnozę ponownie.");
    }
    wAssistant = toolWindow(L"PakerRepairAssistant", L"Asystent Paker", 640, 380);
    if (!wAssistant) { EnableWindow(wMain, TRUE); return; }
    HWND edit = ctl(L"EDIT", L"", WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER, 12, 12, 616, 318, wAssistant, 0);
    SendMessageW(edit, WM_SETTEXT, 0, (LPARAM)out.c_str());
    HWND close = ctl(L"BUTTON", L"Zamknij", WS_TABSTOP, 508, 340, 120, 30, wAssistant, IDCANCEL);
    SetFocus(close);
}
static void layout() {
    RECT r; GetClientRect(wMain, &r);
    int W = r.right, H = r.bottom;
    HWND ad = GetDlgItem(wMain, B_AD);          // baner na samym dole (nie ma go w środowisku ratunkowym)
    if (ad && (GetWindowLongW(ad, GWL_STYLE) & WS_VISIBLE)) { MoveWindow(ad, 0, H - S(44), W, S(44), TRUE); H -= S(48); }
    MoveWindow(wList, S(12), S(90), W - S(24), H - S(184), TRUE);
    MoveWindow(wHint, S(12), H - S(86), W - S(24), S(52), TRUE);
    MoveWindow(wStatus, S(12), H - S(28), W - S(24), S(20), TRUE);
    ListView_SetColumnWidth(wList, 2, W - S(24) - S(70) - S(110) - GetSystemMetrics(SM_CXVSCROLL) - 6);
}

static LRESULT CALLBACK mainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: if (wList) layout(); return 0;
    case WM_DRAWITEM:
        if (w != B_AD) break;
        adDraw((const DRAWITEMSTRUCT *)l, font, dpi); return TRUE;
    case M_AD: {                                  // pobrano świeżą listę banerów
        HWND ad = GetDlgItem(h, B_AD);
        ShowWindow(ad, adReload() ? SW_SHOW : SW_HIDE);
        layout(); InvalidateRect(ad, NULL, TRUE);
        return 0;
    }
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize = {S(920), S(420)}; return 0;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case B_DIAG: if (!busy) startDiag(); break;
        case B_REPORT: saveReport(); break;
        case B_ASSISTANT: openAssistant(); break;
        case B_USB: openUsb(); break;
        case B_FIX: openFix(); break;
        case B_COPY: openBackup(); break;
        case B_DRV: openDrivers(); break;
        case B_FEEDBACK: ShellExecuteW(h, L"open", L"https://mail.google.com/mail/?view=cm&fs=1&to=j.kusa87@gmail.com&su=System%20Repair%20by%20Paker%20" VERSION, NULL, NULL, SW_SHOWNORMAL); break;
        case B_AD: adOpen(h); break;
        case B_SITE: ShellExecuteW(h, L"open", L"https://jkusa87-art.github.io/", NULL, NULL, SW_SHOWNORMAL); break;
        case B_CMD: ShellExecuteW(h, L"open", L"cmd.exe", NULL, NULL, SW_SHOWNORMAL); break;
        case B_REBOOT:
            if (MessageBoxW(h, L"Uruchomić komputer ponownie?", L"Restart", MB_YESNO | MB_ICONQUESTION) == IDYES) DestroyWindow(h);
            break;
        }
        return 0;
    case WM_NOTIFY: {
        auto *n = (NMHDR *)l;
        if (n->idFrom != L_LIST) return 0;
        if (n->code == LVN_ITEMCHANGED) {
            auto *lv = (NMLISTVIEW *)l;
            if ((lv->uNewState & LVIS_SELECTED) && lv->iItem >= 0 && lv->iItem < (int)findings.size()) {
                Finding &f = findings[lv->iItem];
                SetWindowTextW(wHint, (f.text + (f.hint.empty() ? L"" : L"\r\n" + f.hint)).c_str());
            }
        }
        if (n->code == NM_CUSTOMDRAW) {
            auto *cd = (NMLVCUSTOMDRAW *)l;
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                static const COLORREF bg[] = {RGB(232, 246, 232), RGB(255, 255, 255), RGB(255, 243, 205), RGB(253, 222, 222)};
                cd->clrTextBk = bg[cd->nmcd.lItemlParam];
            }
            return CDRF_DODEFAULT;
        }
        return 0;
    }
    case M_STEP: { auto *s = (std::wstring *)l; SetWindowTextW(wStatus, s->c_str()); delete s; return 0; }
    case M_DIAG: {
        auto *r = (std::vector<Finding> *)l; findings = *r; delete r;
        assistantComplete = true; assistantTime = now();
        fill(); enable(true);
        int bad = 0, warn = 0;
        for (auto &f : findings) { bad += f.level == BAD; warn += f.level == WARN; }
        SetWindowTextW(wStatus, (L"Gotowe. Błędy: " + std::to_wstring(bad) + L", uwagi: " + std::to_wstring(warn) + L". Niczego nie zmieniono.").c_str());
        return 0;
    }
    case WM_CLOSE: if (busy) return 0; DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)w, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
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
    visualStyles();
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES}; InitCommonControlsEx(&ic);
    HDC dc = GetDC(NULL); dpi = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(NULL, dc);
    pe = inWinPE();
    demo = GetEnvironmentVariableW(L"PAKER_DEMO", NULL, 0) != 0;
    font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    WNDCLASSW wc = {}; wc.hInstance = hi; wc.hCursor = LoadCursorW(NULL, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.lpfnWndProc = mainProc; wc.lpszClassName = L"PakerRepair"; RegisterClassW(&wc);
    wc.lpfnWndProc = usbProc; wc.lpszClassName = L"PakerUsb"; RegisterClassW(&wc);
    wc.lpfnWndProc = fixProc; wc.lpszClassName = L"PakerFix"; RegisterClassW(&wc);
    wc.lpfnWndProc = drvProc; wc.lpszClassName = L"PakerDrv"; RegisterClassW(&wc);
    wc.lpfnWndProc = bakProc; wc.lpszClassName = L"PakerBak"; RegisterClassW(&wc);
    wc.lpfnWndProc = assistantProc; wc.lpszClassName = L"PakerRepairAssistant"; RegisterClassW(&wc);
    wMain = CreateWindowExW(0, L"PakerRepair", L"System Repair by Paker " VERSION, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                            S(940), S(560), NULL, NULL, hi, NULL);
    ctl(L"BUTTON", L"Diagnozuj", 0, 12, 12, 120, 32, wMain, B_DIAG);
    ctl(L"BUTTON", L"Napraw…", 0, 140, 12, 110, 32, wMain, B_FIX);
    ctl(L"BUTTON", L"Kopia plików…", 0, 258, 12, 120, 32, wMain, B_COPY);
    ctl(L"BUTTON", L"Sterowniki…", 0, 386, 12, 110, 32, wMain, B_DRV);
    ctl(L"BUTTON", L"Zapisz raport", 0, 504, 12, 110, 32, wMain, B_REPORT);
    if (pe) {
        ctl(L"BUTTON", L"Wiersz polecenia", 0, 622, 12, 135, 32, wMain, B_CMD);
        ctl(L"BUTTON", L"Restart", 0, 765, 12, 90, 32, wMain, B_REBOOT);
    } else {
        ctl(L"BUTTON", L"Pendrive ratunkowy…", 0, 622, 12, 160, 32, wMain, B_USB);
        ctl(L"BUTTON", L"Uwagi", 0, 790, 12, 60, 32, wMain, B_FEEDBACK);
        ctl(L"BUTTON", L"Strona", 0, 856, 12, 60, 32, wMain, B_SITE);
        ctl(L"BUTTON", L"", BS_OWNERDRAW, 0, 520, 920, 44, wMain, B_AD);
        if (!adReload()) ShowWindow(GetDlgItem(wMain, B_AD), SW_HIDE);
        adStart(wMain, M_AD);
    }
    ctl(L"BUTTON", L"Asystent Paker", WS_TABSTOP, 12, 52, 200, 30, wMain, B_ASSISTANT);
    wList = ctl(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER, 0, 0, 10, 10, wMain, L_LIST);
    ListView_SetExtendedListViewStyle(wList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const wchar_t *cols[] = {L"Stan", L"Obszar", L"Co wykryto"};
    const int widths[] = {70, 110, 500};
    for (int i = 0; i < 3; i++) {
        LVCOLUMNW c = {}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)trl(cols[i]); c.cx = S(widths[i]);
        ListView_InsertColumn(wList, i, &c);
    }
    wHint = ctl(L"STATIC", L"", 0, 0, 0, 10, 10, wMain, 0);
    wStatus = ctl(L"STATIC", L"Kliknij „Diagnozuj”. Diagnoza niczego nie zmienia.", 0, 0, 0, 10, 10, wMain, 0);
    layout();
    ShowWindow(wMain, pe ? SW_MAXIMIZE : show);
    if (demo) {
        findings = {{INFO, L"System", L"Tryb rozruchu: UEFI, Secure Boot włączony.", L""},
                    {OK, L"Rozruch", L"Partycja EFI na dysku 0: pliki rozruchowe są na miejscu.", L""},
                    {BAD, L"Rozruch", L"Wpisy BCD wskazujące nieistniejącą partycję: 1.", L"Typowe po klonowaniu dysku lub zmianie partycji – odbuduj rozruch (bcdboot)."},
                    {WARN, L"Aktualizacje", L"Windows 11 (kompilacja 26100) na C: są niedokończone operacje aktualizacji (pending.xml).", L""},
                    {OK, L"Aktualizacje", L"C:: magazyn składników bez oznaczonych uszkodzeń.", L""}};
        assistantComplete = true; assistantTime = now();
        fill();
    }
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        HWND top = wAssistant ? wAssistant : wFix ? wFix : wDrv ? wDrv : wBak ? wBak : wUsb ? wUsb : wMain;
        if (!IsDialogMessageW(top, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return 0;
}
