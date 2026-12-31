// Standard aktualizacji rodziny Paker (w programach na Electronie: desktop/wznowienie.js). Menedżer albo instalator prosi otwarty program,
// żeby się zamknął; po aktualizacji program otwiera się z tym samym. W środowisku ratunkowym (WinRE) nie działa.
//   <program>.gotowy              – program działa i rozumie prośbę
//   <program>-<cokolwiek>.zamknij – prośba; program kasuje ją, gdy teraz nie może się zamknąć (wtedy nikt go nie zabija)
#pragma once
#include <windows.h>
#include <shlobj.h>
#include <set>
#include <string>
#include <vector>

namespace wznow {
enum { TIMER = 7701 };
inline std::wstring dir, id;
inline FILETIME started;
inline std::set<std::wstring> refused;
inline std::wstring known(int csidl) { wchar_t p[MAX_PATH]; return SUCCEEDED(SHGetFolderPathW(NULL, csidl | CSIDL_FLAG_CREATE, NULL, 0, p)) ? p : L""; }
inline unsigned long long num(const FILETIME &t) { return ((unsigned long long)t.dwHighDateTime << 32) | t.dwLowDateTime; }
inline std::wstring ready() { return dir + L"\\" + id + L".gotowy"; }

inline void listen(HWND h) {
    wchar_t p[MAX_PATH]; GetModuleFileNameW(NULL, p, MAX_PATH);
    id = p; id = id.substr(id.find_last_of(L'\\') + 1); id = id.substr(0, id.find_last_of(L'.'));
    std::wstring base = known(CSIDL_COMMON_APPDATA); if (base.empty()) return;
    CreateDirectoryW((base + L"\\Paker").c_str(), NULL); dir = base + L"\\Paker\\aktualizacja"; CreateDirectoryW(dir.c_str(), NULL);
    GetSystemTimeAsFileTime(&started);
    HANDLE f = CreateFileW(ready().c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) { dir.clear(); return; } // brak dostępu: aktualizacja działa jak dawniej
    CloseHandle(f); SetTimer(h, TIMER, 400, NULL);
}
inline void stop() { if (!dir.empty()) DeleteFileW(ready().c_str()); }
// Świeża prośba, na którą jeszcze nie odpowiedzieliśmy; pusto = nie ma.
inline std::wstring asked() {
    WIN32_FIND_DATAW d; HANDLE f = FindFirstFileW((dir + L"\\" + id + L"-*.zamknij").c_str(), &d); if (f == INVALID_HANDLE_VALUE) return L"";
    FILETIME now; GetSystemTimeAsFileTime(&now); const unsigned long long s = 10000000ULL; std::wstring found;
    do { std::wstring p = dir + L"\\" + d.cFileName; if (!refused.count(p) && num(d.ftLastWriteTime) + s >= num(started) && num(d.ftLastWriteTime) + 120 * s > num(now)) found = p; } while (found.empty() && FindNextFileW(f, &d));
    FindClose(f); return found;
}
inline void answer(const std::wstring &request) { refused.insert(request); DeleteFileW(request.c_str()); }

// Stan do przywrócenia: wiersze tekstu w pliku użytkownika.
inline std::wstring file() { std::wstring d = known(CSIDL_APPDATA) + L"\\Paker"; CreateDirectoryW(d.c_str(), NULL); return d + L"\\" + id + L"-wznow.txt"; }
inline bool save(const std::vector<std::wstring> &rows) {
    std::string out;
    for (auto r : rows) {
        for (auto &c : r) if (c == L'\r' || c == L'\n') c = L'\x1f'; // jeden wpis = jeden wiersz
        int n = WideCharToMultiByte(CP_UTF8, 0, r.c_str(), (int)r.size(), NULL, 0, NULL, NULL); std::string u(n, 0);
        WideCharToMultiByte(CP_UTF8, 0, r.c_str(), (int)r.size(), &u[0], n, NULL, NULL); out += u + "\n";
    }
    HANDLE f = CreateFileW(file().c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; bool ok = WriteFile(f, out.data(), (DWORD)out.size(), &w, NULL) && w == out.size(); CloseHandle(f); return ok;
}
// Zwraca zapamiętane wiersze (najwyżej z ostatniej doby) i kasuje plik.
inline std::vector<std::wstring> load() {
    std::vector<std::wstring> rows; if (dir.empty()) return rows;
    HANDLE f = CreateFileW(file().c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return rows;
    FILETIME t = {}, now; GetFileTime(f, NULL, NULL, &t); GetSystemTimeAsFileTime(&now);
    std::string in; char b[4096]; DWORD n; while (ReadFile(f, b, sizeof b, &n, NULL) && n) in.append(b, n);
    CloseHandle(f); DeleteFileW(file().c_str()); if (num(t) + 86400ULL * 10000000ULL < num(now)) return rows;
    for (size_t a = 0, e; (e = in.find('\n', a)) != std::string::npos; a = e + 1) {
        int k = MultiByteToWideChar(CP_UTF8, 0, in.data() + a, (int)(e - a), NULL, 0); std::wstring r(k, 0);
        MultiByteToWideChar(CP_UTF8, 0, in.data() + a, (int)(e - a), &r[0], k); for (auto &c : r) if (c == L'\x1f') c = L'\n'; rows.push_back(r);
    }
    return rows;
}
}
