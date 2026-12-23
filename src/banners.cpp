#include "banners.h"
#include <cstdlib>
#include <map>

namespace {
struct Json {
    char type = 'n'; // o – obiekt, a – tablica, s – napis, n – reszta
    std::string s;
    std::map<std::string, Json> o;
    std::vector<Json> a;
    const Json *get(const char *k) const { auto i = o.find(k); return i == o.end() ? nullptr : &i->second; }
    std::string str(const char *k) const { auto v = get(k); return v && v->type == 's' ? v->s : ""; }
};

struct Reader {
    const char *p, *end;
    void space() { while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    bool eat(char c) { space(); if (p < end && *p == c) { p++; return true; } return false; }
    static void utf8(std::string &s, unsigned c) {
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
        else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    }
    bool hex(unsigned &c) {
        if (end - p < 4) return false;
        std::string h(p, p + 4); char *e; c = (unsigned)strtoul(h.c_str(), &e, 16); p += 4;
        return *e == 0;
    }
    bool text(std::string &s) {
        if (!eat('"')) return false;
        while (p < end && *p != '"') {
            if (*p != '\\') { s += *p++; continue; }
            if (++p >= end) return false;
            char c = *p++;
            if (c == 'n') s += '\n';
            else if (c == 't') s += '\t';
            else if (c == 'u') {
                unsigned u, low;
                if (!hex(u)) return false;
                if (u >= 0xD800 && u < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                    p += 2;
                    if (!hex(low)) return false;
                    u = 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00);
                }
                utf8(s, u);
            } else if (c != 'r' && c != 'b' && c != 'f') s += c;
        }
        return p < end && *p++ == '"';
    }
    bool value(Json &v, int depth) {
        space();
        if (p >= end || depth > 8) return false;
        if (*p == '"') { v.type = 's'; return text(v.s); }
        if (eat('{')) {
            v.type = 'o';
            if (eat('}')) return true;
            do {
                std::string k;
                if (!text(k) || !eat(':') || !value(v.o[k], depth + 1)) return false;
            } while (eat(','));
            return eat('}');
        }
        if (eat('[')) {
            v.type = 'a';
            if (eat(']')) return true;
            do {
                v.a.emplace_back();
                if (!value(v.a.back(), depth + 1)) return false;
            } while (eat(','));
            return eat(']');
        }
        const char *from = p; // liczby, true, false, null – niepotrzebne
        while (p < end && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n' && *p != '\r') p++;
        return p > from;
    }
};

// obrazki tylko z naszej strony: ścieżka względem niej
std::string own(std::string u) {
    const std::string site = PAKER_SITE;
    if (u.compare(0, site.size(), site) == 0) u.erase(0, site.size());
    if (u.find("://") != std::string::npos || u.find("..") != std::string::npos) return "";
    while (!u.empty() && u[0] == '/') u.erase(0, 1);
    return u;
}
}

std::string cacheName(const std::string &path) {
    std::string n = path;
    for (char &c : n)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-')) c = '_';
    return n;
}

bool parseBanners(const std::string &json, const std::string &platform, const std::string &me, std::vector<Banner> &out, const std::string &lang) {
    Json root;
    size_t skip = json.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    Reader r{json.data() + skip, json.data() + json.size()};
    if (!r.value(root, 0) || root.type != 'o') return false;
    const Json *list = root.get("banners");
    if (!list || list->type != 'a') return false;
    out.clear();
    for (auto &b : list->a) {
        if (b.type != 'o') continue;
        Banner n;
        n.id = b.str("id");
        if (!n.id.empty() && n.id == me) continue;
        const Json *p = b.get("platforms");
        if (p && p->type == 'a') {
            bool here = false;
            for (auto &x : p->a) here = here || x.s == platform;
            if (!here) continue;
        }
        n.title = b.str("title");
        if (const Json *names = b.get("titles")) { std::string own = names->str(lang.c_str()); if (!own.empty()) n.title = own; }
        const Json *t = b.get("text");
        if (t) n.text = t->type == 's' ? t->s : t->str(lang.c_str());
        if (t && t->type == 'o' && n.text.empty()) n.text = t->str("pl");
        std::string url = b.str("url");
        bool plain = url.compare(0, 8, "https://") == 0 && url.find_first_of("\" ") == std::string::npos;
        n.url = plain ? url : PAKER_SITE;
        n.icon = own(b.str("icon"));
        n.image = own(b.str("image"));
        out.push_back(n);
    }
    return true;
}
