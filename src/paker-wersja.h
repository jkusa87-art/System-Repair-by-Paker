// Wspolne dla programow Paker w C++ na Windows: "Znaleziono nowa wersje: Aktualizuj / Pomin".
// Najnowsze numery sa w https://pakersoft.com/versions.json (bez limitow GitHuba). "Pomin" dotyczy tylko tej jednej wersji.
// Wzor: jkusa87-art.github.io/wspolne/paker-wersja.h. winhttp jest wczytywane w locie: srodowisko ratunkowe moze go nie miec.
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <cstring>
#include <string>
#include <thread>

namespace paker_wersja {
// logika bez Windows: sprawdzana w tescie
inline bool parts(const std::string &s, int v[3]) {
    size_t i = !s.empty() && s[0] == 'v'; v[0] = v[1] = v[2] = 0;
    for (int n = 0; n < 3; n++) {
        size_t from = i; while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - from < 6) v[n] = v[n] * 10 + (s[i++] - '0');
        if (i == from) return false;
        if (n < 2) { if (i >= s.size() || s[i] != '.') return false; i++; }
    }
    return true;
}
inline bool newer(const std::string &a, const std::string &b) {
    int x[3], y[3]; if (!parts(a, x) || !parts(b, y)) return false;
    for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] > y[i];
    return false;
}
// wartosc napisu "key": "..." wewnatrz j[from, to)
inline std::string field(const std::string &j, const char *key, size_t from, size_t to) {
    size_t k = j.find("\"" + std::string(key) + "\"", from); if (k >= to) return "";
    k = j.find(':', k); if (k >= to) return "";
    k = j.find_first_not_of(" \t\r\n", k + 1); if (k >= to || j[k] != '"') return "";
    size_t e = j.find('"', k + 1); return e >= to ? "" : j.substr(k + 1, e - k - 1);
}
inline bool find(const std::string &j, const std::string &app, std::string &version, std::string &url) {
    size_t a = j.find("\"apps\""); if (a == std::string::npos) return false;
    a = j.find("\"" + app + "\"", a); if (a == std::string::npos) return false;
    size_t b = j.find('{', a), e = b; if (b == std::string::npos) return false;
    for (int d = 0; e < j.size(); e++) { if (j[e] == '{') d++; else if (j[e] == '}' && --d == 0) break; }
    int v[3]; const char *ours = "https://github.com/jkusa87-art/";
    version = field(j, "version", b, e); url = field(j, "windows", b, e);
    return parts(version, v) && url.compare(0, strlen(ours), ours) == 0 && url.find_first_of(" \"<>^&|%\\") == std::string::npos;
}

inline const wchar_t *const *texts(const char *lang) {
    static const struct { const char *code; const wchar_t *t[4]; } TX[] = {
        {"en", {L"New version found", L"Version {v} is available, and you have {m}.", L"Update", L"Skip"}},
        {"pl", {L"Znaleziono now\u0105 wersj\u0119", L"Dost\u0119pna jest wersja {v}, a masz {m}.", L"Aktualizuj", L"Pomi\u0144"}},
        {"de", {L"Neue Version gefunden", L"Version {v} ist verf\u00fcgbar, Sie haben {m}.", L"Aktualisieren", L"\u00dcberspringen"}},
        {"fr", {L"Nouvelle version trouv\u00e9e", L"La version {v} est disponible, vous avez la {m}.", L"Mettre \u00e0 jour", L"Ignorer"}},
        {"es", {L"Hay una versi\u00f3n nueva", L"Est\u00e1 disponible la versi\u00f3n {v} y tienes la {m}.", L"Actualizar", L"Omitir"}},
        {"it", {L"Trovata una nuova versione", L"\u00c8 disponibile la versione {v}, tu hai la {m}.", L"Aggiorna", L"Salta"}},
        {"pt", {L"Nova vers\u00e3o encontrada", L"A vers\u00e3o {v} est\u00e1 dispon\u00edvel e voc\u00ea tem a {m}.", L"Atualizar", L"Ignorar"}},
        {"nl", {L"Nieuwe versie gevonden", L"Versie {v} is beschikbaar, u hebt {m}.", L"Bijwerken", L"Overslaan"}},
        {"cs", {L"Nalezena nov\u00e1 verze", L"Je dostupn\u00e1 verze {v}, m\u00e1te {m}.", L"Aktualizovat", L"P\u0159esko\u010dit"}},
        {"sk", {L"Na\u0161la sa nov\u00e1 verzia", L"Dostupn\u00e1 je verzia {v}, m\u00e1te {m}.", L"Aktualizova\u0165", L"Presko\u010di\u0165"}},
        {"uk", {L"\u0417\u043d\u0430\u0439\u0434\u0435\u043d\u043e \u043d\u043e\u0432\u0443 \u0432\u0435\u0440\u0441\u0456\u044e", L"\u0414\u043e\u0441\u0442\u0443\u043f\u043d\u0430 \u0432\u0435\u0440\u0441\u0456\u044f {v}, \u0430 \u0443 \u0432\u0430\u0441 {m}.", L"\u041e\u043d\u043e\u0432\u0438\u0442\u0438", L"\u041f\u0440\u043e\u043f\u0443\u0441\u0442\u0438\u0442\u0438"}},
        {"ru", {L"\u041d\u0430\u0439\u0434\u0435\u043d\u0430 \u043d\u043e\u0432\u0430\u044f \u0432\u0435\u0440\u0441\u0438\u044f", L"\u0414\u043e\u0441\u0442\u0443\u043f\u043d\u0430 \u0432\u0435\u0440\u0441\u0438\u044f {v}, \u0430 \u0443 \u0432\u0430\u0441 {m}.", L"\u041e\u0431\u043d\u043e\u0432\u0438\u0442\u044c", L"\u041f\u0440\u043e\u043f\u0443\u0441\u0442\u0438\u0442\u044c"}},
        {"tr", {L"Yeni s\u00fcr\u00fcm bulundu", L"{v} s\u00fcr\u00fcm\u00fc haz\u0131r, sizdeki s\u00fcr\u00fcm {m}.", L"G\u00fcncelle", L"Atla"}},
        {"zh", {L"\u53d1\u73b0\u65b0\u7248\u672c", L"\u6700\u65b0\u7248\u672c\u4e3a {v}\uff0c\u60a8\u5f53\u524d\u7684\u7248\u672c\u4e3a {m}\u3002", L"\u66f4\u65b0", L"\u8df3\u8fc7"}},
    };
    for (auto &x : TX) if (lang && !strcmp(x.code, lang)) return x.t;
    return TX[0].t;
}

inline bool download(std::string &out) {
    HMODULE m = LoadLibraryW(L"winhttp.dll"); if (!m) return false;
#define PW(name) auto p##name = reinterpret_cast<decltype(&WinHttp##name)>(reinterpret_cast<void *>(GetProcAddress(m, "WinHttp" #name)))
    PW(Open); PW(Connect); PW(OpenRequest); PW(SendRequest); PW(ReceiveResponse); PW(QueryHeaders); PW(ReadData); PW(CloseHandle); PW(SetTimeouts);
#undef PW
    if (!pOpen || !pConnect || !pOpenRequest || !pSendRequest || !pReceiveResponse || !pQueryHeaders || !pReadData || !pCloseHandle || !pSetTimeouts) return false;
    bool ok = false; out.clear(); HINTERNET s = pOpen(L"PakerWersja/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0); if (!s) return false;
    pSetTimeouts(s, 8000, 8000, 8000, 15000);
    HINTERNET c = pConnect(s, L"pakersoft.com", INTERNET_DEFAULT_HTTPS_PORT, 0), q = c ? pOpenRequest(c, L"GET", L"/versions.json", NULL, NULL, NULL, WINHTTP_FLAG_SECURE) : NULL;
    DWORD st = 0, n = sizeof st;
    if (q && pSendRequest(q, NULL, 0, NULL, 0, 0, 0) && pReceiveResponse(q, NULL) && pQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &st, &n, NULL) && st == 200) {
        char b[8192]; DWORD g = 0; while ((ok = pReadData(q, b, sizeof b, &g)) && g) { out.append(b, g); if (out.size() > 500000) { ok = false; break; } }
    }
    if (q) pCloseHandle(q);
    if (c) pCloseHandle(c);
    pCloseHandle(s); return ok;
}

inline std::wstring wide(const std::string &s) { return std::wstring(s.begin(), s.end()); } // numery i adresy to ASCII
struct Names { HHOOK hook; const wchar_t *yes, *no; };
inline Names &names() { static thread_local Names n = {}; return n; }
inline LRESULT CALLBACK rename(int code, WPARAM w, LPARAM l) {
    Names &n = names();
    if (code == HCBT_ACTIVATE) { SetDlgItemTextW((HWND)w, IDYES, n.yes); SetDlgItemTextW((HWND)w, IDNO, n.no); }
    return CallNextHookEx(n.hook, code, w, l);
}
// true = Aktualizuj
inline bool ask(const wchar_t *name, const std::string &v, const std::string &mine, const char *lang) {
    const wchar_t *const *t = texts(lang); std::wstring msg = std::wstring(t[0]) + L"\n\n" + t[1];
    auto put = [&](const wchar_t *k, const std::string &x) { size_t i = msg.find(k); if (i != std::wstring::npos) msg.replace(i, 3, wide(x)); };
    put(L"{v}", v); put(L"{m}", mine);
    Names &n = names(); n.yes = t[2]; n.no = t[3]; n.hook = SetWindowsHookExW(WH_CBT, rename, NULL, GetCurrentThreadId());
    int r = MessageBoxW(NULL, msg.c_str(), name, MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND);
    if (n.hook) UnhookWindowsHookEx(n.hook);
    n.hook = NULL; return r == IDYES;
}
// lang: funkcja, bo jezyk mozna zmienic w czasie pracy; again = program dziala caly czas, wiec pyta tez co dobe
inline void check(const wchar_t *name, const char *app, const char *mine, const char *(*lang)(), bool again = false) {
    std::wstring title = name; std::string id = app, m = mine;
    std::thread([=] {
        for (Sleep(8000);; Sleep(24u * 3600 * 1000)) {
            std::string j, v, url; const wchar_t *KEY = L"Software\\Paker\\Wersje"; std::wstring wid = wide(id);
            if (download(j) && find(j, id, v, url) && newer(v, m)) {
                wchar_t skip[32] = L""; DWORD z = sizeof skip - 2; RegGetValueW(HKEY_CURRENT_USER, KEY, wid.c_str(), RRF_RT_REG_SZ, NULL, skip, &z);
                if (wide(v) != skip) {
                    // gra, film albo prezentacja na calym ekranie: czekamy
                    for (QUERY_USER_NOTIFICATION_STATE q; SHQueryUserNotificationState(&q) == S_OK && (q == QUNS_BUSY || q == QUNS_RUNNING_D3D_FULL_SCREEN || q == QUNS_PRESENTATION_MODE);) Sleep(30000);
                    if (ask(title.c_str(), v, m, lang())) ShellExecuteW(NULL, L"open", wide(url).c_str(), NULL, NULL, SW_SHOWNORMAL);
                    else { std::wstring w = wide(v); RegSetKeyValueW(HKEY_CURRENT_USER, KEY, wid.c_str(), REG_SZ, w.c_str(), (DWORD)((w.size() + 1) * sizeof(wchar_t))); }
                }
            }
            if (!again) return;
        }
    }).detach();
}
}
