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
    else if (d.system) why = L"z tego dysku działa system";
    else if (d.hasWindows) why = L"na dysku jest Windows";
    else if (d.size < 2000000000ULL) why = L"za mały (minimum 2 GB)";
    else if (d.size > 260000000000ULL) why = L"większy niż 256 GB – to raczej dysk z danymi";
    else return true;
    return false;
}

std::wstring diskpartScript(const UsbDisk &d, wchar_t letter) {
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
