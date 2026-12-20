#include "connect_preview.h"
#include <charconv>
#include <system_error>

namespace {
constexpr std::uint64_t maxSafe = 9007199254740991ULL;
constexpr std::uint64_t maxAge = 120000;
bool consume(std::string_view& s, std::string_view expected) {
    if (s.substr(0, expected.size()) != expected) return false;
    s.remove_prefix(expected.size()); return true;
}
bool lowerHex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }
}
std::optional<ConnectPreview> parseCleanerPreview(std::string_view s, std::uint64_t now) {
    if (s.size() > 1024 || now > maxSafe || !consume(s, R"({"version":1,"id":")")) return std::nullopt;
    if (s.size() < 32) return std::nullopt;
    auto id = s.substr(0,32);
    for (char c : id) if (!lowerHex(c)) return std::nullopt;
    s.remove_prefix(32);
    if (!consume(s,R"(","source":"cleaner","target":"system-repair","kind":"system-issue","observedAt":)")) return std::nullopt;
    auto end=s.find(',');
    if (end == std::string_view::npos || end == 0 || end > 16 || (end > 1 && s.front()=='0')) return std::nullopt;
    std::uint64_t at=0;
    auto result=std::from_chars(s.data(),s.data()+end,at);
    if (result.ec!=std::errc{} || result.ptr!=s.data()+end || at>maxSafe || at>now || now-at>=maxAge) return std::nullopt;
    s.remove_prefix(end);
    // Only the one known measured observation is supported; incomplete/other counts would be ambiguous.
    if (s != R"(,"state":"observed","count":1})") return std::nullopt;
    return ConnectPreview{std::string(id),at,1};
}
