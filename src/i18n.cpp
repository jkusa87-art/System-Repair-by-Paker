#include "i18n.h"
#include <windows.h>
#include <map>
#include <vector>

static const char *RAW =
#include "i18n_data.inc"
;

static int langIndex() {
    int own = uiLanguage(); if (own >= 0 && own < 14) return own;
    // kolejność kolumn: pl en de fr es it pt nl cs sk uk ru tr zh
    WORD p = PRIMARYLANGID(GetUserDefaultUILanguage());
    switch (p) {
        case LANG_POLISH: return 0;   case LANG_ENGLISH: return 1;   case LANG_GERMAN: return 2;
        case LANG_FRENCH: return 3;   case LANG_SPANISH: return 4;   case LANG_ITALIAN: return 5;
        case LANG_PORTUGUESE: return 6; case LANG_DUTCH: return 7;   case LANG_CZECH: return 8;
        case LANG_SLOVAK: return 9;   case LANG_UKRAINIAN: return 10; case LANG_RUSSIAN: return 11;
        case LANG_TURKISH: return 12; case LANG_CHINESE: return 13;  default: return 1;
    }
}
const char *langCode() { static const char *c[] = {"pl", "en", "de", "fr", "es", "it", "pt", "nl", "cs", "sk", "uk", "ru", "tr", "zh"}; return c[langIndex()]; }
static std::wstring wide(const std::string &s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    std::wstring w(n, 0), o; MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    for (size_t i = 0; i < w.size(); i++) { // \n i \r w słowniku to znaki końca wiersza
        if (w[i] == L'\\' && i + 1 < w.size() && (w[i + 1] == L'n' || w[i + 1] == L'r')) o += w[++i] == L'n' ? L'\n' : L'\r'; else o += w[i];
    }
    return o;
}
struct Dict {
    int idx = 1; std::map<std::wstring, std::wstring> m; std::vector<std::wstring> prefixes, suffixes;
    Dict() {
        idx = langIndex();
        std::string all = RAW; size_t pos = 0;
        while (pos < all.size()) {
            size_t e = all.find('\n', pos); if (e == std::string::npos) e = all.size();
            std::string line = all.substr(pos, e - pos); pos = e + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::vector<std::string> c; size_t a = 0;
            for (;;) { size_t b = line.find('|', a); if (b == std::string::npos) { c.push_back(line.substr(a)); break; } c.push_back(line.substr(a, b - a)); a = b + 1; }
            if (c.size() != 14) continue;
            std::wstring k = wide(c[0]); m[k] = wide(c[idx]);
            if (k.size() > 2 && (k.back() == L' ' || k.back() == L':')) prefixes.push_back(k);
            if (k.size() > 6 && (k[0] == L':' || k[0] == L',' || k[0] == L' ')) suffixes.push_back(k);
        }
    }
};
static Dict *dict; static std::map<std::wstring, std::wstring> cache; // adresy tekstów są stałe aż do zmiany języka
void trReset() { delete dict; dict = nullptr; cache.clear(); }
std::wstring trs(const std::wstring &pl) {
    if (!dict) dict = new Dict; Dict &d = *dict;
    if (d.idx == 0 || pl.empty()) return pl;
    auto it = d.m.find(pl); if (it != d.m.end()) return it->second;
    // teksty składane: tłumaczony początek + dane + tłumaczona końcówka
    std::wstring s = pl, head, tail;
    if (s.size() > 1 && s.back() == L'.' && !d.m.count(s)) for (auto &x : d.suffixes) if (x.back() != L'.' && s.size() > x.size() && s.compare(s.size() - 1 - x.size(), x.size(), x) == 0) { tail = d.m[x] + L"."; s.resize(s.size() - 1 - x.size()); break; }
    if (tail.empty()) for (auto &x : d.suffixes) if (s.size() > x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0) { tail = d.m[x]; s.resize(s.size() - x.size()); break; }
    for (auto &p : d.prefixes) if (s.compare(0, p.size(), p) == 0) { head = d.m[p]; s.erase(0, p.size()); break; }
    return head + s + tail;
}
const wchar_t *trl(const wchar_t *pl) {
    if (!pl || !*pl) return pl;
    auto it = cache.find(pl); if (it != cache.end()) return it->second.c_str();
    return (cache[pl] = trs(pl)).c_str();
}
