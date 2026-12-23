#include "ad.h"
#include "banners.h"
#include "i18n.h"
#include <shellapi.h>
#include <objidl.h>
#include <cstdio>
#include <string>
#include <vector>

// urlmon i gdiplus są wczytywane w locie: środowisko ratunkowe (WinRE) może ich nie mieć, a program ma się tam uruchomić.
namespace {
const char *const IDS[] = {"paker", "pdf-reader", "office", "pdf-editor", "print-to-pdf", "qr", "wifi-scanner", "battery-info", "hardcheck"};
const Banner BUILT_IN[] = {
    {"pdf-reader", "PDF Reader by Paker", "czyta każdy PDF", PAKER_SITE, "", ""},
    {"paker", "Paker by Paker", "spakuje wszystko", PAKER_SITE, "", ""},
    {"office", "Office by Paker", "napisze, policzy i pokaże", PAKER_SITE, "", ""},
    {"hardcheck", "HardCheck by Paker", "sprawdzi sprzęt przed zakupem", PAKER_SITE, "", ""},
};

Banner current;
HWND window;
UINT changed;

std::wstring wide(const std::string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    std::wstring w(n, 0);
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::wstring dir() {
    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    return n && n < MAX_PATH ? std::wstring(base) + L"\\paker-banners\\" : L"";
}

bool readFile(const std::wstring &path, std::string &out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    char buf[8192]; DWORD n; out.clear();
    while (ReadFile(f, buf, sizeof buf, &n, NULL) && n && out.size() < 300000) out.append(buf, n);
    CloseHandle(f);
    return true;
}

template <class T> T proc(const wchar_t *dll, const char *name) {
    HMODULE m = GetModuleHandleW(dll);
    if (!m) m = LoadLibraryW(dll);
    return m ? reinterpret_cast<T>(reinterpret_cast<void *>(GetProcAddress(m, name))) : nullptr;
}

bool download(const std::string &path, const std::wstring &to) {
    typedef HRESULT(WINAPI * Get)(void *, LPCWSTR, LPCWSTR, DWORD, void *);
    static const Get get = proc<Get>(L"urlmon.dll", "URLDownloadToFileW");
    return get && get(NULL, wide(PAKER_SITE + path).c_str(), to.c_str(), 0, NULL) == S_OK;
}

DWORD WINAPI fetch(LPVOID) {
    std::wstring d = dir();
    if (d.empty()) return 0;
    CreateDirectoryW(d.c_str(), NULL);
    std::wstring tmp = d + L"banners.tmp";
    std::string json;
    std::vector<Banner> list;
    if (!download("banners.json", tmp) || !readFile(tmp, json) || !parseBanners(json, "windows", "system-repair", list, langCode())) return 0;
    for (auto &b : list)
        for (const std::string &p : {b.icon, b.image})
            if (!p.empty()) download(p, d + wide(cacheName(p)));
    if (MoveFileExW(tmp.c_str(), (d + L"banners.json").c_str(), MOVEFILE_REPLACE_EXISTING)) PostMessageW(window, changed, 0, 0);
    return 0;
}

// ── GDI+ (płaskie API) ──
struct Startup { UINT32 version; void *callback; BOOL noThread, noCodecs; };
typedef int(WINAPI * PStart)(ULONG_PTR *, const Startup *, void *);
typedef int(WINAPI * PFromFile)(const WCHAR *, void **);
typedef int(WINAPI * PFromStream)(IStream *, void **);
typedef int(WINAPI * PGraphics)(HDC, void **);
typedef int(WINAPI * PDraw)(void *, void *, int, int, int, int);
typedef int(WINAPI * PSize)(void *, UINT *);
typedef int(WINAPI * PMode)(void *, int);
typedef int(WINAPI * POne)(void *);

bool gdiplus() {
    static int ok = -1;
    if (ok < 0) {
        static ULONG_PTR token;
        Startup s = {1, NULL, FALSE, FALSE};
        PStart start = proc<PStart>(L"gdiplus.dll", "GdiplusStartup");
        ok = start && start(&token, &s, NULL) == 0;
    }
    return ok != 0;
}

void *fileImage(const std::string &path) {
    if (path.empty() || dir().empty() || !gdiplus()) return nullptr;
    std::string data; void *img = nullptr;
    std::wstring file = dir() + wide(cacheName(path));
    if (!readFile(file, data)) return nullptr;
    PFromFile load = proc<PFromFile>(L"gdiplus.dll", "GdipCreateBitmapFromFile");
    return load && load(file.c_str(), &img) == 0 ? img : nullptr;
}

void *builtInImage(const std::string &id) {
    if (!gdiplus()) return nullptr;
    for (int i = 0; i < (int)(sizeof IDS / sizeof *IDS); i++) {
        if (id != IDS[i]) continue;
        HRSRC res = FindResourceW(NULL, MAKEINTRESOURCEW(200 + i), MAKEINTRESOURCEW(10)); // RCDATA
        if (!res) return nullptr;
        DWORD size = SizeofResource(NULL, res);
        HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, size);
        if (!mem) return nullptr;
        CopyMemory(GlobalLock(mem), LockResource(LoadResource(NULL, res)), size);
        GlobalUnlock(mem);
        IStream *stream = nullptr; void *img = nullptr;
        if (CreateStreamOnHGlobal(mem, TRUE, &stream) != S_OK) { GlobalFree(mem); return nullptr; }
        PFromStream load = proc<PFromStream>(L"gdiplus.dll", "GdipCreateBitmapFromStream");
        if (load) load(stream, &img);
        stream->Release();
        return img;
    }
    return nullptr;
}

void drawImage(HDC dc, void *img, int x, int y, int w, int h) {
    void *g = nullptr;
    PGraphics create = proc<PGraphics>(L"gdiplus.dll", "GdipCreateFromHDC");
    PDraw draw = proc<PDraw>(L"gdiplus.dll", "GdipDrawImageRectI");
    PMode mode = proc<PMode>(L"gdiplus.dll", "GdipSetInterpolationMode");
    POne done = proc<POne>(L"gdiplus.dll", "GdipDeleteGraphics");
    if (!create || !draw || !mode || !done || create(dc, &g) != 0) return;
    mode(g, 7); // wysoka jakość
    draw(g, img, x, y, w, h);
    done(g);
}

void freeImage(void *img) {
    POne f = proc<POne>(L"gdiplus.dll", "GdipDisposeImage");
    if (img && f) f(img);
}
}

bool adReload() {
    static const unsigned turn = (unsigned)(GetTickCount64() / 1000);
    std::string json;
    std::vector<Banner> list;
    if (dir().empty() || !readFile(dir() + L"banners.json", json) || !parseBanners(json, "windows", "system-repair", list, langCode()))
    {
        list.assign(BUILT_IN, BUILT_IN + 4);
        static const char *const EN[] = {"reads any PDF", "packs everything", "writes, counts and presents", "checks hardware before you buy"};
        if (std::string(langCode()) != "pl") for (int i = 0; i < 4; i++) list[i].text = EN[i];
    }
    if (list.empty()) return false;
    current = list[turn % list.size()];
    return true;
}

void adStart(HWND w, UINT m) {
    window = w; changed = m;
    CloseHandle(CreateThread(NULL, 0, fetch, NULL, 0, NULL));
}

void adOpen(HWND owner) {
    ShellExecuteW(owner, L"open", wide(current.url).c_str(), NULL, NULL, SW_SHOWNORMAL);
}

// nazwa, hasło i przycisk w obwódce na białym pasku, przed nimi ikona; albo własna grafika na cały pasek
void adDraw(const DRAWITEMSTRUCT *d, HFONT font, int dpi, COLORREF back, COLORREF edge, COLORREF text, COLORREF muted, const wchar_t *see) {
    auto S = [dpi](int v) { return MulDiv(v, dpi, 96); };
    HDC dc = d->hDC; RECT r = d->rcItem;
    HBRUSH paper = CreateSolidBrush(back); FillRect(dc, &r, paper); DeleteObject(paper);
    RECT line = {r.left, r.top, r.right, r.top + 1};
    HBRUSH grey = CreateSolidBrush(edge); FillRect(dc, &line, grey); DeleteObject(grey);

    if (void *picture = fileImage(current.image)) {
        UINT w = 0, h = 0;
        PSize width = proc<PSize>(L"gdiplus.dll", "GdipGetImageWidth"), height = proc<PSize>(L"gdiplus.dll", "GdipGetImageHeight");
        if (width && height) { width(picture, &w); height(picture, &h); }
        if (w && h) {
            int ph = S(40), pw = MulDiv(w, ph, h);
            if (pw > r.right) { pw = r.right; ph = MulDiv(h, pw, w); }
            drawImage(dc, picture, (r.right - pw) / 2, (r.bottom - ph) / 2 + 1, pw, ph);
            freeImage(picture);
            return;
        }
        freeImage(picture);
    }

    std::wstring name = wide(current.title), slogan = wide(current.text);
    LOGFONTW lf; GetObjectW(font, sizeof lf, &lf); lf.lfWeight = FW_BOLD;
    HFONT bold = CreateFontIndirectW(&lf);
    SIZE t, x, o;
    HGDIOBJ old = SelectObject(dc, bold);
    GetTextExtentPoint32W(dc, name.c_str(), (int)name.size(), &t);
    GetTextExtentPoint32W(dc, see, lstrlenW(see), &o);
    SelectObject(dc, font);
    GetTextExtentPoint32W(dc, slogan.c_str(), (int)slogan.size(), &x);
    void *icon = fileImage(current.icon);
    if (!icon) icon = builtInImage(current.id);
    int gap = S(10), pill = o.cx + S(28), h = S(28), pic = icon ? S(32) + gap : 0;
    int left = (r.right - (pic + t.cx + gap + x.cx + gap + pill)) / 2, top = (r.bottom - h) / 2;
    if (icon) { drawImage(dc, icon, left, (r.bottom - S(32)) / 2, S(32), S(32)); freeImage(icon); }
    left += pic;
    SetBkMode(dc, TRANSPARENT);
    const UINT f = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX;
    SelectObject(dc, bold); SetTextColor(dc, text);
    RECT a = {left, r.top, left + t.cx, r.bottom}; DrawTextW(dc, name.c_str(), -1, &a, f);
    SelectObject(dc, font); SetTextColor(dc, muted);
    RECT b = {a.right + gap, r.top, a.right + gap + x.cx, r.bottom}; DrawTextW(dc, slogan.c_str(), -1, &b, f);
    RECT c = {b.right + gap, top, b.right + gap + pill, top + h};
    HPEN pen = CreatePen(PS_SOLID, S(2), RGB(240, 138, 36));
    HGDIOBJ oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, c.left, c.top, c.right, c.bottom, h, h);
    SelectObject(dc, bold); SetTextColor(dc, text);
    DrawTextW(dc, see, -1, &c, f | DT_CENTER);
    if (d->itemState & ODS_FOCUS) { RECT fr = c; InflateRect(&fr, -S(4), -S(4)); DrawFocusRect(dc, &fr); }
    SelectObject(dc, oldPen); SelectObject(dc, oldBrush); SelectObject(dc, old);
    DeleteObject(pen); DeleteObject(bold);
}
