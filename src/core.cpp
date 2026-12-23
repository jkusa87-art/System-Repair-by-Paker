#include "core.h"
#include <cwctype>
#include <sstream>

std::wstring lower(std::wstring s) { for (auto &c : s) c = towlower(c); return s; }

// Nazwy elementów BCD (device, path...) nie są tłumaczone, nagłówki są – czytamy tylko elementy.
std::vector<BcdEntry> parseBcd(const std::wstring &out) {
    std::vector<BcdEntry> all; BcdEntry cur; bool dirty = false;
    std::wistringstream in(out); std::wstring line;
    auto flush = [&] { if (dirty) all.push_back(cur); cur = BcdEntry(); dirty = false; };
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        if (line.empty() || line.rfind(L"---", 0) == 0) { flush(); continue; }
        size_t sp = line.find(L' ');
        if (sp == std::wstring::npos) continue;
        std::wstring key = lower(line.substr(0, sp));
        size_t v = line.find_first_not_of(L' ', sp);
        std::wstring val = v == std::wstring::npos ? L"" : line.substr(v);
        if (key == L"device") { cur.device = val; dirty = true; }
        else if (key == L"osdevice") { cur.osdevice = val; dirty = true; }
        else if (key == L"path") { cur.path = val; dirty = true; }
        else if (key == L"systemroot") { cur.systemroot = val; dirty = true; }
    }
    flush();
    return all;
}

void checkBcd(const std::wstring &out, int code, std::vector<Finding> &f) {
    if (code != 0) {
        f.push_back({BAD, L"Rozruch", L"Nie da się odczytać konfiguracji rozruchu (BCD).",
                     L"Plik BCD może być uszkodzony – do odbudowy przez bcdboot."});
        return;
    }
    int loaders = 0, broken = 0;
    for (auto &e : parseBcd(out)) {
        std::wstring p = lower(e.path);
        if (p.find(L"\\winload.") == std::wstring::npos) continue;
        loaders++;
        if (lower(e.device) == L"unknown" || lower(e.osdevice) == L"unknown") broken++;
    }
    if (!loaders)
        f.push_back({BAD, L"Rozruch", L"W BCD nie ma żadnego wpisu uruchamiającego Windows.", L"Odbuduj rozruch (bcdboot)."});
    else if (broken)
        f.push_back({BAD, L"Rozruch", L"Wpisy BCD wskazujące nieistniejącą partycję: " + std::to_wstring(broken) + L".",
                     L"Typowe po klonowaniu dysku lub zmianie partycji – odbuduj rozruch (bcdboot)."});
    else
        f.push_back({OK, L"Rozruch", L"BCD czytelne, wpisy Windows: " + std::to_wstring(loaders) + L".", L""});
}

void checkDism(const std::wstring &out, int code, const std::wstring &where, std::vector<Finding> &f) {
    std::wstring o = lower(out);
    if (o.find(L"no component store corruption detected") != std::wstring::npos)
        f.push_back({OK, L"Aktualizacje", where + L": magazyn składników bez oznaczonych uszkodzeń.", L""});
    else if (o.find(L"cannot be repaired") != std::wstring::npos)
        f.push_back({BAD, L"Aktualizacje", where + L": magazyn składników uszkodzony i nie do naprawy.",
                     L"Naprawa przez instalację Windows „w miejscu” (z zachowaniem plików)."});
    else if (o.find(L"is repairable") != std::wstring::npos)
        f.push_back({WARN, L"Aktualizacje", where + L": magazyn składników uszkodzony, da się naprawić.",
                     L"DISM /RestoreHealth, a potem SFC /scannow."});
    else
        f.push_back({INFO, L"Aktualizacje", where + L": DISM nie odpowiedział (kod " + std::to_wstring(code) + L").", L""});
}

// Kasujemy wyłącznie dyski USB, na których nie ma ani Windows, ani bieżącego rozruchu.
bool usbAllowed(const UsbDisk &d, std::wstring &why) {
    if (!d.usb) why = L"to nie jest dysk USB";
    else if (d.number < 0 || d.serial.empty() || d.name.empty()) why = L"brak wiarygodnego identyfikatora dysku";
    else if (!d.layoutKnown) why = L"nie można zweryfikować układu partycji";
    else if (d.protectedLayout) why = L"zawiera partycję rozruchową lub niedostępny wolumin";
    else if (d.system) why = L"z tego dysku działa system";
    else if (d.hasWindows) why = L"na dysku jest Windows";
    else if (d.size < 2000000000ULL) why = L"za mały (minimum 2 GB)";
    else if (d.size > 260000000000ULL) why = L"większy niż 256 GB – to raczej dysk z danymi";
    else return true;
    return false;
}

bool sameUsbDisk(const UsbDisk &selected, const UsbDisk &now) {
    std::wstring why;
    return usbAllowed(selected, why) && usbAllowed(now, why) &&
           selected.number == now.number && selected.size == now.size &&
           selected.name == now.name && selected.serial == now.serial;
}

std::wstring diskpartScript(const UsbDisk &d, wchar_t letter) {
    std::wstring why;
    if (!usbAllowed(d, why) || letter < L'E' || letter > L'Z') return L"";
    std::wstring s = L"select disk " + std::to_wstring(d.number) + L"\r\nclean\r\ncreate partition primary";
    if (d.size > 30000000000ULL) s += L" size=16000";   // FAT32 formatuje się do 32 GB
    s += L"\r\nformat fs=fat32 quick label=PAKER\r\nassign letter=";
    s += letter;
    s += L"\r\nexit\r\n";
    return s;
}

std::wstring sizeText(uint64_t b) {
    wchar_t buf[64];
    if (b >= 1000000000ULL) swprintf(buf, 64, L"%.1f GB", b / 1e9);
    else swprintf(buf, 64, L"%.0f MB", b / 1e6);
    return buf;
}

std::wstring reportText(const std::vector<Finding> &f, const std::wstring &when) {
    static const wchar_t *names[] = {L"OK", L"INFO", L"UWAGA", L"BŁĄD"};
    std::wstring r = L"System Repair by Paker – raport\r\n" + when + L"\r\n\r\n";
    for (auto &x : f) {
        r += L"[" + std::wstring(names[x.level]) + L"] " + x.area + L": " + x.text + L"\r\n";
        if (!x.hint.empty()) r += L"    " + x.hint + L"\r\n";
    }
    return r;
}

// Kolejność ma znaczenie: najpierw dysk, potem magazyn składników, potem SFC (korzysta z magazynu).
const ActionInfo ACTIONS[A_COUNT] = {
    {L"chkdsk", L"Sprawdź system plików (chkdsk)", true, true},
    {L"dism", L"Napraw magazyn składników (DISM)", true, false},
    {L"sfc", L"Napraw pliki systemowe (SFC)", true, true},
    {L"boot", L"Odbuduj rozruch (bcdboot, z kopią BCD)", true, true},
    {L"wu", L"Zresetuj Windows Update", true, true},
    {L"profile", L"Napraw uszkodzony profil (logowanie na profil tymczasowy)", true, true},
    {L"revert", L"Cofnij zawieszone aktualizacje", false, true},
    {L"uninstall", L"Odinstaluj ostatnią aktualizację", true, true},
};

int fixFor(const Finding &f) {
    if (f.level < WARN) return -1;
    auto has = [&](const wchar_t *t) { return (f.text + L"\n" + f.hint).find(t) != std::wstring::npos; };
    if (has(L"bcdboot")) return A_BOOT;
    if (has(L"winload")) return A_SFC;
    if (has(L"magazyn składników uszkodzony, da się")) return A_DISM;
    if (has(L"pending.xml")) return A_REVERT;
    return -1;
}

// „12/16/2026 1:02 AM” z DISM /English -> liczba do porównania
static long long dismTime(const std::wstring &s) {
    int mo, d, y, h, mi; wchar_t ap = 0;
    if (swscanf(s.c_str(), L"%d/%d/%d %d:%d %lc", &mo, &d, &y, &h, &mi, &ap) < 5) return 0;
    if (ap == L'P' && h < 12) h += 12;
    if (ap == L'A' && h == 12) h = 0;
    return ((((long long)y * 100 + mo) * 100 + d) * 100 + h) * 100 + mi;
}

std::vector<Package> parsePackages(const std::wstring &out) {
    std::vector<Package> all;
    std::wistringstream in(out); std::wstring line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        size_t c = line.find(L" : ");
        if (c == std::wstring::npos) continue;
        std::wstring k = line.substr(0, c), v = line.substr(c + 3);
        while (!k.empty() && k.back() == L' ') k.pop_back();
        if (k == L"Package Identity") all.push_back({v, L"", L"", 0});
        else if (all.empty()) continue;
        else if (k == L"State") all.back().state = v;
        else if (k == L"Release Type") all.back().type = v;
        else if (k == L"Install Time") all.back().when = dismTime(v);
    }
    return all;
}

// Tylko zwykłe aktualizacje – dodatków, sterowników i funkcji nie ruszamy.
std::wstring latestUpdate(const std::vector<Package> &p) {
    const Package *best = NULL;
    for (auto &x : p) {
        if (x.state != L"Installed" || (x.type != L"Update" && x.type != L"Security Update")) continue;
        if (lower(x.name).find(L"servicingstack") != std::wstring::npos) continue;
        if (!best || x.when > best->when) best = &x;
    }
    return best ? best->name : L"";
}

// SFC pisze w UTF-16, reszta narzędzi w stronie kodowej konsoli.
std::wstring decodeOutput(const std::string &raw, std::wstring (*oem)(const std::string &)) {
    size_t zeros = 0;
    for (size_t i = 1; i < raw.size(); i += 2) if (!raw[i]) zeros++;
    if (raw.size() < 8 || zeros < raw.size() / 4) return oem(raw);
    std::wstring s;
    for (size_t i = 0; i + 1 < raw.size(); i += 2) {
        wchar_t c = (unsigned char)raw[i] | ((unsigned char)raw[i + 1] << 8);
        if (c && c != 0xFEFF) s += c;
    }
    return s;
}

// Tylko jednoznaczna partycja na dysku wybranej instalacji.
int pickBootPart(const std::vector<BootPart> &parts, int disk, bool uefi) {
    if (disk < 0) return -1;
    int match = -1;
    for (size_t i = 0; i < parts.size(); i++) {
        if (parts[i].disk != disk || (uefi ? !parts[i].esp : !parts[i].active)) continue;
        if (match >= 0) return -1;
        match = (int)i;
    }
    return match;
}

// Tylko sterowniki dodane do Windows (oemNN.inf) – wbudowanych DISM tu nie pokazuje.
std::vector<Driver> parseDrivers(const std::wstring &out) {
    std::vector<Driver> all;
    std::wistringstream in(out); std::wstring line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        size_t c = line.find(L" : ");
        if (c == std::wstring::npos) continue;
        std::wstring k = line.substr(0, c), v = line.substr(c + 3);
        while (!k.empty() && k.back() == L' ') k.pop_back();
        if (k == L"Published Name") {
            std::wstring n = lower(v);
            // nazwa trafia do wiersza poleceń, więc przyjmujemy tylko oem<liczba>.inf
            bool ok = n.size() > 7 && n.rfind(L"oem", 0) == 0 && n.substr(n.size() - 4) == L".inf" &&
                      n.substr(3, n.size() - 7).find_first_not_of(L"0123456789") == std::wstring::npos;
            all.push_back({ok ? n : L"", L"", L"", L"", L"", 0});
        }
        else if (all.empty()) continue;
        else if (k == L"Original File Name") all.back().original = v;
        else if (k == L"Class Name") all.back().cls = v;
        else if (k == L"Provider Name") all.back().provider = v;
        else if (k == L"Version") all.back().version = v;
    }
    std::vector<Driver> good;
    for (auto &d : all) if (!d.published.empty()) good.push_back(d);
    return good;
}

// Bez sterownika kontrolera dysków system nie wystartuje – takich nie usuwamy.
bool driverProtected(const Driver &d) {
    std::wstring c = lower(d.cls);
    return c == L"scsiadapter" || c == L"hdc" || c == L"diskdrive" || c == L"volume" || c == L"system";
}

bool skipUser(const std::wstring &n) {
    std::wstring s = lower(n);
    return s == L"." || s == L".." || s == L"public" || s == L"default" || s == L"default user" || s == L"all users" || s == L"defaultuser0";
}
