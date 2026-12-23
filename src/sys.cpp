#include <windows.h>
#include <winioctl.h>
#include <winsvc.h>
#include <objbase.h>
#include <cstddef>
#include <vector>
#include <algorithm>
#include "sys.h"

typedef std::function<void(const std::wstring &)> Step;

static std::wstring sys32() { wchar_t b[MAX_PATH]; GetSystemDirectoryW(b, MAX_PATH); return b; }
static std::wstring winDir() { wchar_t b[MAX_PATH]; GetSystemWindowsDirectoryW(b, MAX_PATH); return b; }
static bool exists(const std::wstring &p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static bool regKey(HKEY root, const wchar_t *k) {
    HKEY h; if (RegOpenKeyExW(root, k, 0, KEY_READ | KEY_WOW64_64KEY, &h)) return false; RegCloseKey(h); return true;
}
static bool regDword(HKEY root, const wchar_t *k, const wchar_t *v, DWORD &out) {
    DWORD n = 4; return RegGetValueW(root, k, v, RRF_RT_REG_DWORD, NULL, &out, &n) == ERROR_SUCCESS;
}

bool inWinPE() { return regKey(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT"); }

// Uruchamia narzędzie systemowe z System32, bez okna, i zbiera jego wyjście.
static std::wstring fromOem(const std::string &raw) {
    int len = MultiByteToWideChar(CP_OEMCP, 0, raw.data(), (int)raw.size(), NULL, 0);
    std::wstring s(len, 0);
    if (len) MultiByteToWideChar(CP_OEMCP, 0, raw.data(), (int)raw.size(), &s[0], len);
    return s;
}

static int run(const std::wstring &exe, const std::wstring &args, std::wstring &out) {
    out.clear();
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE r, w;
    if (!CreatePipe(&r, &w, &sa, 0)) return -1;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = {}; si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    si.hStdOutput = w; si.hStdError = w;
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + sys32() + L"\\" + exe + L"\" " + args;
    std::vector<wchar_t> c(cmd.begin(), cmd.end()); c.push_back(0);
    BOOL ok = CreateProcessW(NULL, c.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    CloseHandle(w);
    if (!ok) { CloseHandle(r); return -1; }
    std::string raw; char buf[4096]; DWORD n;
    while (ReadFile(r, buf, sizeof buf, &n, NULL) && n) raw.append(buf, n);
    CloseHandle(r);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    out = decodeOutput(raw, fromOem);
    return (int)code;
}

struct Volume {
    std::wstring root;          // "C:\" albo "\\?\Volume{..}\" (bez litery)
    std::wstring guid;          // zawsze ścieżka woluminu
    int disk = -1;
    bool esp = false, mbrActive = false, locked = false, readable = false;
};

static std::vector<Volume> volumes() {
    static const GUID ESP = {0xc12a7328, 0xf81f, 0x11d2, {0xba, 0x4b, 0x00, 0xa0, 0xc9, 0x3e, 0xc9, 0x3b}};
    std::vector<Volume> out;
    wchar_t name[MAX_PATH];
    HANDLE find = FindFirstVolumeW(name, MAX_PATH);
    if (find == INVALID_HANDLE_VALUE) return out;
    do {
        Volume v; v.guid = v.root = name;
        wchar_t paths[1024]; DWORD got;
        if (GetVolumePathNamesForVolumeNameW(name, paths, 1024, &got) && paths[0]) v.root = paths;
        std::wstring dev = v.guid.substr(0, v.guid.size() - 1);
        HANDLE h = CreateFileW(dev.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            PARTITION_INFORMATION_EX pi; DWORD n;
            if (DeviceIoControl(h, IOCTL_DISK_GET_PARTITION_INFO_EX, NULL, 0, &pi, sizeof pi, &n, NULL)) {
                if (pi.PartitionStyle == PARTITION_STYLE_GPT) v.esp = IsEqualGUID(pi.Gpt.PartitionType, ESP);
                if (pi.PartitionStyle == PARTITION_STYLE_MBR) v.mbrActive = pi.Mbr.BootIndicator;
            }
            VOLUME_DISK_EXTENTS ex;
            if (DeviceIoControl(h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, NULL, 0, &ex, sizeof ex, &n, NULL) && ex.NumberOfDiskExtents == 1)
                v.disk = ex.Extents[0].DiskNumber;
            CloseHandle(h);
        }
        if (GetDriveTypeW(v.guid.c_str()) == DRIVE_CDROM) continue;
        DWORD flags;
        v.readable = GetVolumeInformationW(v.guid.c_str(), NULL, 0, NULL, NULL, &flags, NULL, 0) != FALSE;
        if (!v.readable)
            v.locked = GetLastError() == 0x80310000;   // FVE_E_LOCKED_VOLUME
        out.push_back(v);
    } while (FindNextVolumeW(find, name, MAX_PATH));
    FindVolumeClose(find);
    return out;
}

static bool hasWindows(const Volume &v) {
    // X: to dysk w pamięci samego WinPE
    if (inWinPE() && !v.root.empty() && towupper(v.root[0]) == L'X') return false;
    return exists(v.root + L"Windows\\System32\\config\\SYSTEM");
}

static std::wstring fileVersion(const std::wstring &path) {
    DWORD dummy, n = GetFileVersionInfoSizeW(path.c_str(), &dummy);
    if (!n) return L"";
    std::vector<char> data(n);
    VS_FIXEDFILEINFO *fi; UINT len;
    if (!GetFileVersionInfoW(path.c_str(), 0, n, data.data()) || !VerQueryValueW(data.data(), L"\\", (void **)&fi, &len)) return L"";
    int build = HIWORD(fi->dwFileVersionLS);
    return std::wstring(build >= 22000 ? L"Windows 11" : build >= 10240 ? L"Windows 10" : L"starszy Windows") + L" (kompilacja " + std::to_wstring(build) + L")";
}

static std::wstring label(const Volume &v) {
    if (v.root.size() == 3 && v.root[1] == L':') return v.root.substr(0, 2);
    return L"dysk " + std::to_wstring(v.disk) + L" (bez litery)";
}

// „C” zamiast „C:” przed dwukropkiem w komunikacie
static std::wstring head(const Volume &v) {
    std::wstring s = label(v);
    if (!s.empty() && s.back() == L':') s.pop_back();
    return s;
}

static void checkBootFiles(const std::vector<Volume> &vols, bool uefi, std::vector<Finding> &f) {
    std::wstring store;
    int found = 0;
    for (auto &v : vols) {
        if (uefi ? !v.esp : !v.mbrActive) continue;
        found++;
        std::wstring where = (uefi ? L"Partycja EFI na dysku " : L"Aktywna partycja na dysku ") + std::to_wstring(v.disk);
        std::wstring mgr = v.root + (uefi ? L"EFI\\Microsoft\\Boot\\bootmgfw.efi" : L"bootmgr");
        std::wstring bcd = v.root + (uefi ? L"EFI\\Microsoft\\Boot\\BCD" : L"Boot\\BCD");
        if (!exists(mgr)) f.push_back({BAD, L"Rozruch", where + L": brak menedżera rozruchu Windows.", L"Odbuduj rozruch (bcdboot)."});
        else if (!exists(bcd)) f.push_back({BAD, L"Rozruch", where + L": brak pliku BCD.", L"Odbuduj rozruch (bcdboot)."});
        else {
            f.push_back({OK, L"Rozruch", where + L": pliki rozruchowe są na miejscu.", L""});
            if (store.empty()) store = bcd;
        }
        if (uefi && !exists(v.root + L"EFI\\Boot\\bootx64.efi"))
            f.push_back({INFO, L"Rozruch", where + L": brak zapasowego pliku EFI\\Boot\\bootx64.efi.", L"Niektóre płyty po resecie BIOS-u startują tylko z niego."});
        ULARGE_INTEGER avail, total, freeb;
        if (GetDiskFreeSpaceExW(v.guid.c_str(), &avail, &total, &freeb) && freeb.QuadPart < 10000000)
            f.push_back({WARN, L"Rozruch", where + L": mało miejsca (" + sizeText(freeb.QuadPart) + L").", L"Aktualizacje Windows mogą się na tym wywracać."});
    }
    if (!found)
        f.push_back({BAD, L"Rozruch", uefi ? L"Nie znaleziono partycji EFI." : L"Nie znaleziono aktywnej partycji.", L"Bez niej Windows nie wystartuje."});
    std::wstring out; int code;
    if (!inWinPE()) code = run(L"bcdedit.exe", L"/enum all", out);
    else if (!store.empty()) code = run(L"bcdedit.exe", L"/store \"" + store + L"\" /enum all", out);
    else return;
    checkBcd(out, code, f);
}

static void checkInstall(const Volume &v, const Step &step, std::vector<Finding> &f) {
    bool online = !inWinPE() && lower(winDir()).rfind(lower(v.root), 0) == 0;
    std::wstring ver = fileVersion(v.root + L"Windows\\System32\\ntoskrnl.exe");
    std::wstring name = (ver.empty() ? L"Windows" : ver) + L" na " + label(v);
    f.push_back({INFO, L"System", name + (online ? L" – uruchomiony." : L"."), L""});
    if (!exists(v.root + L"Windows\\System32\\winload.efi") && !exists(v.root + L"Windows\\System32\\winload.exe"))
        f.push_back({BAD, L"Rozruch", name + L": brak pliku winload.", L"Uszkodzone pliki systemowe – SFC /scannow z pendrive'a."});
    ULARGE_INTEGER avail, total, freeb;
    if (GetDiskFreeSpaceExW(v.root.c_str(), &avail, &total, &freeb)) {
        bool low = freeb.QuadPart < 10000000000ULL;
        f.push_back({low ? WARN : OK, L"Aktualizacje", head(v) + L": wolne " + sizeText(freeb.QuadPart) + L".",
                     low ? L"Poniżej 10 GB duże aktualizacje często się nie instalują." : L""});
    }
    if (exists(v.root + L"Windows\\WinSxS\\pending.xml"))
        f.push_back({WARN, L"Aktualizacje", name + L": są niedokończone operacje aktualizacji (pending.xml).",
                     L"Jeśli system się zapętla: cofnięcie operacji (DISM /RevertPendingActions) z pendrive'a."});
    step(L"DISM sprawdza magazyn składników: " + label(v) + L"…");
    std::wstring out;
    std::wstring target = online ? L"/Online" : L"/Image:\"" + v.root.substr(0, v.root.size() - 1) + L"\\\\\"";
    int code = run(L"Dism.exe", L"/English " + target + L" /Cleanup-Image /CheckHealth", out);
    checkDism(out, code, head(v), f);
}

static void checkOnlineUpdates(std::vector<Finding> &f) {
    if (regKey(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Component Based Servicing\\RebootPending") ||
        regKey(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate\\Auto Update\\RebootRequired"))
        f.push_back({WARN, L"Aktualizacje", L"System czeka na ponowne uruchomienie.", L"Uruchom komputer ponownie przed dalszą diagnozą."});
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return;
    const wchar_t *names[] = {L"wuauserv", L"BITS", L"TrustedInstaller", L"CryptSvc"};
    int off = 0;
    for (auto n : names) {
        SC_HANDLE s = OpenServiceW(scm, n, SERVICE_QUERY_CONFIG);
        if (!s) continue;
        DWORD need = 0; QueryServiceConfigW(s, NULL, 0, &need);
        std::vector<char> b(need + 1);
        auto *cfg = (QUERY_SERVICE_CONFIGW *)b.data();
        if (need && QueryServiceConfigW(s, cfg, need, &need) && cfg->dwStartType == SERVICE_DISABLED) {
            off++;
            f.push_back({WARN, L"Aktualizacje", std::wstring(L"Usługa ") + n + L" jest wyłączona.", L"Bez niej aktualizacje nie działają."});
        }
        CloseServiceHandle(s);
    }
    CloseServiceHandle(scm);
    if (!off) f.push_back({OK, L"Aktualizacje", L"Usługi aktualizacji nie są wyłączone.", L""});
}

std::wstring findWinreWim() {
    std::wstring a = winDir() + L"\\System32\\Recovery\\Winre.wim";
    if (!inWinPE() && exists(a)) return a;
    int sysDisk = -1;
    auto vols = volumes();
    for (auto &v : vols) if (lower(winDir()).rfind(lower(v.root), 0) == 0) sysDisk = v.disk;
    std::wstring other;
    for (auto &v : vols) {
        std::wstring p = v.root + L"Recovery\\WindowsRE\\Winre.wim";
        if (!exists(p)) continue;
        if (v.disk == sysDisk) return p;
        other = p;
    }
    return other;
}

std::vector<Finding> diagnose(const Step &step) {
    std::vector<Finding> f;
    FIRMWARE_TYPE ft = FirmwareTypeUnknown; GetFirmwareType(&ft);
    bool uefi = ft != FirmwareTypeBios;
    DWORD sb = 0;
    std::wstring mode = uefi ? L"UEFI" : L"BIOS (Legacy)";
    if (uefi && regDword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State", L"UEFISecureBootEnabled", sb))
        mode += sb ? L", Secure Boot włączony" : L", Secure Boot wyłączony";
    f.push_back({INFO, L"System", L"Tryb rozruchu: " + mode + (inWinPE() ? L". Uruchomiono z pendrive'a ratunkowego." : L"."), L""});
    step(L"Szukam partycji i systemów…");
    auto vols = volumes();
    for (auto &v : vols)
        if (v.locked) f.push_back({WARN, L"System", head(v) + L": partycja zablokowana przez BitLocker.", L"Do sprawdzenia i naprawy potrzebny jest klucz odzyskiwania."});
    step(L"Sprawdzam rozruch…");
    checkBootFiles(vols, uefi, f);
    int installs = 0;
    for (auto &v : vols) if (hasWindows(v)) { installs++; checkInstall(v, step, f); }
    if (!installs) f.push_back({BAD, L"System", L"Nie znaleziono żadnej instalacji Windows.", L"Sprawdź, czy dysk jest widoczny i nie jest zaszyfrowany."});
    if (!inWinPE()) checkOnlineUpdates(f);
    if (findWinreWim().empty())
        f.push_back({WARN, L"System", L"Nie znaleziono środowiska odzyskiwania (Winre.wim).", L"Opcje „Napraw komputer” mogą nie działać."});
    else f.push_back({OK, L"System", L"Środowisko odzyskiwania (WinRE) jest na dysku.", L""});
    return f;
}

static bool diskInfo(int number, UsbDisk &d) {
    std::wstring path = L"\\\\.\\PhysicalDrive" + std::to_wstring(number);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    STORAGE_PROPERTY_QUERY q = {}; q.PropertyId = StorageDeviceProperty; q.QueryType = PropertyStandardQuery;
    alignas(STORAGE_DEVICE_DESCRIPTOR) char buf[4096] = {};
    DWORD descriptorBytes = 0, n = 0;
    GET_LENGTH_INFORMATION li = {};
    bool ok = DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, buf, sizeof buf, &descriptorBytes, NULL) &&
              descriptorBytes >= offsetof(STORAGE_DEVICE_DESCRIPTOR, RawDeviceProperties) &&
              DeviceIoControl(h, IOCTL_DISK_GET_LENGTH_INFO, NULL, 0, &li, sizeof li, &n, NULL);
    // Rozpoznaj EFI i aktywne partycje także wtedy, gdy nie mają litery.
    alignas(DRIVE_LAYOUT_INFORMATION_EX) char layoutBuf[65536] = {};
    DWORD layoutBytes = 0;
    d.layoutKnown = DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, NULL, 0, layoutBuf, sizeof layoutBuf, &layoutBytes, NULL) != FALSE;
    d.protectedLayout = false;
    if (d.layoutKnown) {
        auto *layout = reinterpret_cast<const DRIVE_LAYOUT_INFORMATION_EX *>(layoutBuf);
        size_t header = offsetof(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry);
        if (layoutBytes < header || layout->PartitionCount > (layoutBytes - header) / sizeof(PARTITION_INFORMATION_EX)) d.layoutKnown = false;
        else {
            static const GUID ESP = {0xc12a7328, 0xf81f, 0x11d2, {0xba, 0x4b, 0x00, 0xa0, 0xc9, 0x3e, 0xc9, 0x3b}};
            for (DWORD i = 0; i < layout->PartitionCount; i++) {
                const auto &part = layout->PartitionEntry[i];
                if ((part.PartitionStyle == PARTITION_STYLE_GPT && IsEqualGUID(part.Gpt.PartitionType, ESP)) ||
                    (part.PartitionStyle == PARTITION_STYLE_MBR && part.Mbr.BootIndicator)) d.protectedLayout = true;
            }
        }
    }
    CloseHandle(h);
    if (!ok) return false;
    auto *desc = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR *>(buf);
    auto str = [&](DWORD off) {
        std::wstring s;
        if (off && off < descriptorBytes) for (const char *p = buf + off; p < buf + descriptorBytes && *p; p++) s += (wchar_t)(unsigned char)*p;
        size_t a = s.find_first_not_of(L' '), b = s.find_last_not_of(L' ');
        return a == std::wstring::npos ? std::wstring() : s.substr(a, b - a + 1);
    };
    std::wstring vendor = str(desc->VendorIdOffset), product = str(desc->ProductIdOffset);
    d.number = number; d.size = li.Length.QuadPart; d.usb = desc->BusType == BusTypeUsb;
    d.name = vendor.empty() ? product : vendor + L" " + product;
    d.serial = str(desc->SerialNumberOffset);
    d.system = d.hasWindows = false;
    wchar_t self[MAX_PATH]; GetModuleFileNameW(NULL, self, MAX_PATH);
    for (auto &v : volumes()) {
        if (v.disk != number) continue;
        if (hasWindows(v)) d.hasWindows = true;
        if (v.esp || v.mbrActive || !v.readable) d.protectedLayout = true;
        if (lower(winDir()).rfind(lower(v.root), 0) == 0 || lower(self).rfind(lower(v.root), 0) == 0) d.system = true;
    }
    return true;
}

std::vector<UsbDisk> usbDisks() {
    std::vector<UsbDisk> out;
    for (int i = 0; i < 32; i++) { UsbDisk d; if (diskInfo(i, d) && d.usb) out.push_back(d); }
    return out;
}

static bool copyFile(const std::wstring &from, const std::wstring &to) {
    if (!CopyFileW(from.c_str(), to.c_str(), FALSE)) return false;
    SetFileAttributesW(to.c_str(), FILE_ATTRIBUTE_NORMAL);
    return true;
}
static bool writeFile(const std::wstring &path, const void *data, DWORD len) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n; bool ok = WriteFile(h, data, len, &n, NULL) && n == len;
    CloseHandle(h);
    return ok;
}
static bool writeAscii(const std::wstring &path, const std::wstring &s) {
    std::string a(s.begin(), s.end());
    return writeFile(path, a.data(), (DWORD)a.size());
}
// Wstawia ten program do obrazu WinRE, żeby startował z pendrive'a.
static std::wstring patchWim(const std::wstring &wim, const std::wstring &mount, const Step &step) {
    std::wstring out;
    step(L"Otwieram obraz ratunkowy (DISM, kilka minut)…");
    if (run(L"Dism.exe", L"/English /Mount-Image /ImageFile:\"" + wim + L"\" /Index:1 /MountDir:\"" + mount + L"\"", out))
        return L"DISM nie otworzył obrazu:\n" + out;
    wchar_t self[MAX_PATH]; GetModuleFileNameW(NULL, self, MAX_PATH);
    std::wstring dst = mount + L"\\Windows\\System32\\";
    bool ok = copyFile(self, dst + L"SystemRepair.exe") &&
              writeAscii(dst + L"winpeshl.ini", L"[LaunchApps]\r\n%SYSTEMDRIVE%\\Windows\\System32\\wpeinit.exe\r\n%SYSTEMDRIVE%\\Windows\\System32\\SystemRepair.exe\r\n");
    step(L"Zapisuję obraz ratunkowy (DISM, kilka minut)…");
    int code = run(L"Dism.exe", L"/English /Unmount-Image /MountDir:\"" + mount + (ok ? L"\" /Commit" : L"\" /Discard"), out);
    if (code) { std::wstring o2; run(L"Dism.exe", L"/English /Unmount-Image /MountDir:\"" + mount + L"\" /Discard", o2); return L"DISM nie zapisał obrazu:\n" + out; }
    return ok ? L"" : L"Nie udało się dodać programu do obrazu.";
}

static std::wstring buildBcd(const std::wstring &store) {
    std::wstring out, s = L"/store \"" + store + L"\" ";
    auto bcd = [&](const std::wstring &a) { return run(L"bcdedit.exe", a, out) == 0; };
    if (!bcd(L"/createstore \"" + store + L"\"")) return out;
    if (!bcd(s + L"/create {ramdiskoptions}") || !bcd(s + L"/set {ramdiskoptions} ramdisksdidevice boot") ||
        !bcd(s + L"/set {ramdiskoptions} ramdisksdipath \\boot\\boot.sdi") ||
        !bcd(s + L"/create /d \"System Repair by Paker\" /application osloader")) return out;
    size_t a = out.find(L'{'), b = out.find(L'}', a);
    if (a == std::wstring::npos || b == std::wstring::npos) return out;
    std::wstring id = out.substr(a, b - a + 1);
    std::wstring ram = L"ramdisk=[boot]\\sources\\boot.wim,{ramdiskoptions}";
    if (bcd(s + L"/set " + id + L" device " + ram) && bcd(s + L"/set " + id + L" osdevice " + ram) &&
        bcd(s + L"/set " + id + L" path \\windows\\system32\\boot\\winload.efi") &&
        bcd(s + L"/set " + id + L" systemroot \\windows") && bcd(s + L"/set " + id + L" winpe yes") &&
        bcd(s + L"/set " + id + L" detecthal yes") && bcd(s + L"/create {bootmgr}") &&
        bcd(s + L"/set {bootmgr} default " + id) && bcd(s + L"/set {bootmgr} displayorder " + id) &&
        bcd(s + L"/set {bootmgr} timeout 0")) return L"";
    return out;
}

std::wstring makeUsb(const UsbDisk &d, const std::wstring &wim, const Step &step) {
    std::wstring why;
    UsbDisk current{};
    if (!usbAllowed(d, why) || !diskInfo(d.number, current) || !sameUsbDisk(d, current))
        return L"Nie można potwierdzić tożsamości i bezpieczeństwa dysku; nic nie skasowano.";
    std::wstring boot = winDir() + L"\\Boot\\";
    std::wstring efi = boot + L"EFI\\bootmgfw.efi", sdi = boot + L"DVD\\EFI\\boot.sdi";
    if (!exists(efi) || !exists(sdi)) return L"W tym Windows brakuje plików rozruchowych (bootmgfw.efi lub boot.sdi).";
    if (!exists(wim)) return L"Nie ma obrazu ratunkowego: " + wim;

    wchar_t tmp[MAX_PATH], id[64];
    GUID guid;
    DWORD tmpLen = GetTempPathW(MAX_PATH, tmp);
    if (!tmpLen || tmpLen >= MAX_PATH || FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, id, 64))
        return L"Nie można przygotować unikalnego folderu roboczego.";
    std::wstring work = std::wstring(tmp) + L"PakerRepair-" + id;
    std::wstring mount = work + L"\\mount", img = work + L"\\boot.wim";
    if (!CreateDirectoryW(work.c_str(), NULL)) return L"Nie można utworzyć folderu roboczego.";
    if (!CreateDirectoryW(mount.c_str(), NULL)) { RemoveDirectoryW(work.c_str()); return L"Nie można utworzyć folderu montowania."; }

    // Najpierw obraz, a pendrive kasujemy dopiero gdy obraz jest gotowy.
    step(L"Kopiuję obraz ratunkowy…");
    std::wstring err;
    if (!copyFile(wim, img)) err = L"Nie udało się skopiować obrazu " + wim;
    if (err.empty()) err = patchWim(img, mount, step);
    if (err.empty()) {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(img.c_str(), GetFileExInfoStandard, &data) || data.nFileSizeHigh != 0 ||
            data.nFileSizeLow == 0 || (uint64_t)data.nFileSizeLow + 256000000ULL > d.size)
            err = L"Obraz nie zmieści się na pendrivie FAT32; nic nie skasowano.";
    }
    wchar_t letter = 0;
    DWORD used = GetLogicalDrives();
    for (wchar_t c = L'Z'; c >= L'E'; c--) if (!(used & (1u << (c - L'A')))) { letter = c; break; }
    if (err.empty() && !letter) err = L"Brak wolnej litery dysku.";
    if (err.empty()) {
        std::wstring script = work + L"\\diskpart.txt", out;
        const std::wstring commands = diskpartScript(d, letter);
        if (commands.empty() || !writeAscii(script, commands)) err = L"Nie udało się bezpiecznie zapisać skryptu; nic nie skasowano.";
        else {
            step(L"Kasuję i formatuję pendrive…");
            UsbDisk now{};
            if (!diskInfo(d.number, now) || !sameUsbDisk(d, now) || (GetLogicalDrives() & (1u << (letter - L'A'))))
                err = L"Dysk lub litera zmieniły się od wyboru; nic nie skasowano.";
            else if (run(L"diskpart.exe", L"/s \"" + script + L"\"", out)) err = L"diskpart zgłosił błąd:\n" + out;
        }
    }
    std::wstring u = std::wstring(1, letter) + L":\\";
    auto destinationMatches = [&]() {
        UsbDisk now{};
        bool mapped = false;
        for (auto &v : volumes()) if (v.disk == d.number && lower(v.root) == lower(u)) mapped = true;
        wchar_t fsname[32] = {}, volumeName[64] = {};
        return mapped && diskInfo(d.number, now) && sameUsbDisk(d, now) &&
            GetVolumeInformationW(u.c_str(), volumeName, 64, NULL, NULL, NULL, fsname, 32) &&
            lower(fsname) == L"fat32" && lower(volumeName) == L"paker";
    };
    if (err.empty() && !destinationMatches())
        err = L"Nie udało się potwierdzić docelowego woluminu po formatowaniu; przerwano kopiowanie.";
    if (err.empty()) {
        step(L"Kopiuję pliki na pendrive…");
        const wchar_t *dirs[] = {L"EFI", L"EFI\\Boot", L"EFI\\Microsoft", L"EFI\\Microsoft\\Boot", L"boot", L"sources", L"Raporty"};
        for (auto dir : dirs) {
            if (!destinationMatches()) { err = L"Pendrive zmienił się podczas kopiowania."; break; }
            CreateDirectoryW((u + dir).c_str(), NULL);
        }
        if (err.empty() && (!destinationMatches() || !copyFile(efi, u + L"EFI\\Boot\\bootx64.efi") || !destinationMatches() || !copyFile(sdi, u + L"boot\\boot.sdi") || !destinationMatches() || !copyFile(img, u + L"sources\\boot.wim")))
            err = L"Nie udało się skopiować plików na pendrive.";
    }
    if (err.empty()) {
        step(L"Tworzę menu rozruchowe…");
        std::wstring e = destinationMatches() ? buildBcd(u + L"EFI\\Microsoft\\Boot\\BCD") : L"Pendrive zmienił się.";
        if (!e.empty()) err = L"Nie udało się utworzyć BCD:\n" + e;
    }
    // Nie czyść rekursywnie – nie usuwaj zawartości obrazu, jeśli DISM nadal go montuje.
    if (RemoveDirectoryW(mount.c_str())) {
        DeleteFileW(img.c_str());
        DeleteFileW((work + L"\\diskpart.txt").c_str());
        RemoveDirectoryW(work.c_str());
    } else if (err.empty()) err = L"Nie udało się posprzątać folderu roboczego: " + work;
    return err;
}

bool writeUtf8(const std::wstring &path, const std::wstring &text) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), NULL, 0, NULL, NULL);
    std::string u(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &u[0], n, NULL, NULL);
    u = "\xEF\xBB\xBF" + u;
    return writeFile(path, u.data(), (DWORD)u.size());
}

std::wstring testMedia(const std::wstring &wim, const std::wstring &dir, const Step &step) {
    std::wstring mount = dir + L"\\mount", img = dir + L"\\boot.wim";
    CreateDirectoryW(dir.c_str(), NULL);
    CreateDirectoryW(mount.c_str(), NULL);
    if (!copyFile(wim, img)) return L"Nie udało się skopiować obrazu.";
    std::wstring err = patchWim(img, mount, step);
    if (err.empty()) err = buildBcd(dir + L"\\BCD");
    return err;
}

std::wstring saveToRescueStick(const std::wstring &text) {
    for (auto &v : volumes()) {
        std::wstring dir = v.root + L"Raporty";
        if (!exists(v.root + L"sources\\boot.wim") || !exists(dir)) continue;
        SYSTEMTIME t; GetLocalTime(&t);
        wchar_t name[64];
        swprintf(name, 64, L"\\raport-%04d%02d%02d-%02d%02d%02d.txt", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        if (writeUtf8(dir + name, text)) return dir + name;
    }
    return L"";
}

// ---------------- naprawy ----------------

std::vector<WinInstall> installs() {
    std::vector<WinInstall> out;
    for (auto &v : volumes()) {
        // bez litery narzędzia Windows nie mają jak wskazać systemu
        if (!hasWindows(v) || v.root.size() != 3 || v.disk < 0 || !v.readable) continue;
        std::wstring ver = fileVersion(v.root + L"Windows\\System32\\ntoskrnl.exe");
        bool online = !inWinPE() && lower(winDir()).rfind(lower(v.root), 0) == 0;
        out.push_back({v.root, (ver.empty() ? L"Windows" : ver) + L" na " + v.root.substr(0, 2), v.disk, online, v.guid});
    }
    return out;
}

static bool sameInstall(const WinInstall &w) {
    if (w.disk < 0 || w.guid.empty()) return false;
    for (const auto &v : volumes())
        if (v.disk == w.disk && lower(v.guid) == lower(w.guid) && lower(v.root) == lower(w.root) &&
            v.readable && hasWindows(v) && (!inWinPE() && lower(winDir()).rfind(lower(v.root), 0) == 0) == w.online)
            return true;
    return false;
}

static std::wstring stamp() {
    SYSTEMTIME t; GetLocalTime(&t); wchar_t b[32];
    swprintf(b, 32, L"%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return b;
}
static bool uefiBoot() { FIRMWARE_TYPE t = FirmwareTypeUnknown; GetFirmwareType(&t); return t != FirmwareTypeBios; }
static std::wstring imageArg(const WinInstall &w) { return w.online ? L"/Online" : L"/Image:" + w.root; }
// Ostatnie linie wyjścia narzędzia – tam jest wynik.
static std::wstring tail(const std::wstring &s) {
    std::vector<std::wstring> lines; std::wstring cur;
    for (wchar_t c : s + L"\n") {
        if (c == L'\n' || c == L'\r') {
            // pomijamy paski postępu
            if (cur.find_first_not_of(L" \t") != std::wstring::npos && cur.find(L'%') == std::wstring::npos) lines.push_back(cur);
            cur.clear();
        } else cur += c;
    }
    std::wstring r;
    for (size_t i = lines.size() > 8 ? lines.size() - 8 : 0; i < lines.size(); i++) r += L"    " + lines[i] + L"\r\n";
    return r;
}

static bool findBootPart(const WinInstall &w, Volume &out) {
    auto vols = volumes();
    std::vector<BootPart> parts;
    for (auto &v : vols) parts.push_back({v.disk, v.esp, v.mbrActive});
    int i = pickBootPart(parts, w.disk, uefiBoot());
    if (i < 0) return false;
    out = vols[i];
    return true;
}

static bool damagedProfiles(HKEY list, std::vector<std::wstring> &sids);
static bool repairProfiles(const WinInstall &w, const std::function<void(const std::wstring &)> &log);

std::wstring planAction(Action a, const WinInstall &w, std::wstring &why) {
    if (!sameInstall(w)) { why = L"wybrana instalacja uległa zmianie"; return L""; }
    const ActionInfo &info = ACTIONS[a];
    if (w.online ? !info.online : !info.offline) {
        why = w.online ? L"działa tylko z pendrive'a ratunkowego" : L"działa tylko w uruchomionym Windows";
        return L"";
    }
    if (a == A_BOOT) {
        Volume v;
        if (!findBootPart(w, v)) { why = L"nie wiadomo, której partycji rozruchowej użyć"; return L""; }
        return std::wstring(info.title) + L" na dysku " + std::to_wstring(v.disk);
    }
    if (a == A_UNINSTALL) {
        std::wstring out;
        if (run(L"Dism.exe", L"/English " + imageArg(w) + L" /Get-Packages /Format:List", out)) { why = L"DISM nie podał listy poprawek"; return L""; }
        std::wstring p = latestUpdate(parsePackages(out));
        if (p.empty()) { why = L"nie ma poprawki, którą można odinstalować"; return L""; }
        return p;   // nazwa pakietu
    }
    return info.title;
}

static bool repairBoot(const WinInstall &w, const std::function<void(const std::wstring &)> &log) {
    Volume v;
    if (!findBootPart(w, v)) { log(L"Nie znaleziono partycji rozruchowej."); return false; }
    bool uefi = uefiBoot(), mounted = false;
    std::wstring root = v.root;
    if (root.size() != 3) {          // partycja EFI zwykle nie ma litery – nadajemy na chwilę
        DWORD used = GetLogicalDrives(); wchar_t letter = 0;
        for (wchar_t c = L'S'; c <= L'Y'; c++) if (!(used & (1u << (c - L'A')))) { letter = c; break; }
        root = std::wstring(1, letter) + L":\\";
        if (!letter || !SetVolumeMountPointW(root.c_str(), v.guid.c_str())) { log(L"Nie można podłączyć partycji rozruchowej."); return false; }
        mounted = true;
    }
    wchar_t currentVolume[MAX_PATH] = {};
    if (!GetVolumeNameForVolumeMountPointW(root.c_str(), currentVolume, MAX_PATH) ||
        lower(currentVolume) != lower(v.guid) || !sameInstall(w)) {
        if (mounted) DeleteVolumeMountPointW(root.c_str());
        log(L"Partycja rozruchowa lub instalacja zmieniła się – przerwano.");
        return false;
    }
    std::wstring bcd = root + (uefi ? L"EFI\\Microsoft\\Boot\\BCD" : L"Boot\\BCD");
    std::wstring backup = bcd + L".paker-" + stamp(), out;
    bool moved = false, ok = true;
    if (exists(bcd)) {
        // w działającym Windows plik jest zajęty, więc kopię robi bcdedit /export
        ok = w.online ? run(L"bcdedit.exe", L"/export \"" + backup + L"\"", out) == 0 : copyFile(bcd, backup);
        if (!ok) log(L"Nie udało się zrobić kopii BCD – przerywam, nic nie zmieniono.");
        else log(L"Kopia starego BCD: " + backup.substr(3));
        // uszkodzony BCD trzeba odsunąć, inaczej bcdboot próbuje go dopisywać
        if (ok && !w.online && run(L"bcdedit.exe", L"/store \"" + bcd + L"\" /enum all", out)) {
            SetFileAttributesW(bcd.c_str(), FILE_ATTRIBUTE_NORMAL);
            moved = DeleteFileW(bcd.c_str());
            if (moved) log(L"Stary BCD był nieczytelny – powstanie od nowa.");
            else { ok = false; log(L"Nie można odsunąć starego BCD – przerwano."); }
        }
    }
    if (ok) {
        std::wstring args = w.root + L"Windows /s " + root.substr(0, 2) + (uefi ? L" /f UEFI" : L" /f BIOS");
        ok = run(L"bcdboot.exe", args, out) == 0;
        log(tail(out));
        if (!ok && moved) {
            if (copyFile(backup, bcd)) log(L"Przywrócono poprzedni BCD.");
            else log(L"UWAGA: nie udało się przywrócić BCD. Kopia: " + backup);
        }
    }
    if (mounted) DeleteVolumeMountPointW(root.c_str());
    return ok;
}

static void service(const wchar_t *verb) {
    for (auto n : {L"wuauserv", L"bits", L"cryptsvc", L"msiserver"}) {
        std::wstring out;
        run(L"net.exe", std::wstring(verb) + L" " + n + (std::wstring(verb) == L"stop" ? L" /y" : L""), out);
    }
}

static bool resetUpdates(const WinInstall &w, const std::function<void(const std::wstring &)> &log) {
    if (w.online) service(L"stop");
    bool ok = true;
    for (auto dir : {L"Windows\\SoftwareDistribution", L"Windows\\System32\\catroot2"}) {
        std::wstring from = w.root + dir, to = from + L".paker-" + stamp();
        if (!exists(from)) continue;
        if (MoveFileW(from.c_str(), to.c_str())) log(L"Odsunięto " + std::wstring(dir) + L" (kopia: " + to.substr(3) + L")");
        else { ok = false; log(L"Nie udało się ruszyć " + std::wstring(dir) + L" – usługa może go nadal używać."); }
    }
    if (w.online) service(L"start");
    return ok;
}

bool runAction(Action a, const WinInstall &w, const std::wstring &plan, const std::function<void(const std::wstring &)> &log) {
    if (!sameInstall(w)) { log(L"Wybrana instalacja uległa zmianie – przerwano."); return false; }
    std::wstring out, drive = w.root.substr(0, 2);
    int code = 0;
    switch (a) {
    case A_BOOT: return repairBoot(w, log);
    case A_WU: return resetUpdates(w, log);
    case A_PROFILE: return repairProfiles(w, log);
    case A_CHKDSK: code = run(L"chkdsk.exe", drive + (w.online ? L" /scan" : L" /f /x"), out); break;
    case A_DISM: code = run(L"Dism.exe", L"/English /Online /Cleanup-Image /RestoreHealth", out); break;
    case A_SFC: code = run(L"sfc.exe", w.online ? L"/scannow" : L"/scannow /offbootdir=" + w.root + L" /offwindir=" + w.root + L"Windows", out); break;
    case A_REVERT: code = run(L"Dism.exe", L"/English " + imageArg(w) + L" /Cleanup-Image /RevertPendingActions", out); break;
    case A_UNINSTALL: code = run(L"Dism.exe", L"/English " + imageArg(w) + L" /Remove-Package /PackageName:" + plan + L" /NoRestart", out); break;
    default: return false;
    }
    log(tail(out));
    // 3010 = udane, wymaga restartu; chkdsk zwraca 1 po naprawieniu błędów
    bool ok = code == 0 || code == 3010 || (a == A_CHKDSK && code == 1);
    if (!ok) log(L"Kod błędu: " + std::to_wstring(code));
    return ok;
}

// ---------------- profil użytkownika ----------------

static const wchar_t *PROFILES = L"Microsoft\\Windows NT\\CurrentVersion\\ProfileList";

// Uszkodzony profil: obok klucza SID leży SID.bak z właściwym folderem użytkownika.
static bool damagedProfiles(HKEY list, std::vector<std::wstring> &sids) {
    wchar_t name[256];
    for (DWORD i = 0;; i++) {
        DWORD n = 256;
        LONG e = RegEnumKeyExW(list, i, name, &n, NULL, NULL, NULL, NULL);
        if (e == ERROR_NO_MORE_ITEMS) return true;
        if (e) return false;
        std::wstring s = name;
        if (s.rfind(L"S-1-5-21-", 0) == 0 && s.size() > 4 && lower(s.substr(s.size() - 4)) == L".bak")
            sids.push_back(s.substr(0, s.size() - 4));
    }
}

static bool fixProfileKeys(const std::wstring &base, const WinInstall &w, const std::function<void(const std::wstring &)> &log) {
    std::wstring path = base + L"\\" + PROFILES;
    HKEY list;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_ALL_ACCESS | KEY_WOW64_64KEY, &list)) { log(L"Nie można otworzyć listy profili."); return false; }
    std::vector<std::wstring> sids;
    bool ok = damagedProfiles(list, sids);
    if (ok && sids.empty()) log(L"Nie ma uszkodzonych profili – nic nie zmieniono.");
    if (ok && !sids.empty()) {
        std::wstring out, backup = w.root + L"Windows\\ProfileList.paker-" + stamp() + L".reg";
        ok = run(L"reg.exe", L"export \"HKLM\\" + path + L"\" \"" + backup + L"\" /y", out) == 0;
        if (ok) log(L"Kopia listy profili: " + backup); else log(L"Nie udało się zrobić kopii rejestru – nic nie zmieniono.");
        for (size_t i = 0; ok && i < sids.size(); i++) {
            std::wstring sid = sids[i], bak = sid + L".bak", folder;
            wchar_t val[MAX_PATH]; DWORD n = sizeof val;
            if (!RegGetValueW(list, bak.c_str(), L"ProfileImagePath", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, NULL, val, &n)) folder = val;
            size_t slash = folder.find_last_of(L'\\');
            std::wstring user = slash == std::wstring::npos ? L"" : folder.substr(slash + 1);
            if (user.empty() || !exists(w.root + L"Users\\" + user)) { log(L"Pomijam " + sid + L": folder profilu nie istnieje."); continue; }
            std::wstring aside = sid + L".paker-" + stamp();
            HKEY cur;
            bool had = !RegOpenKeyExW(list, sid.c_str(), 0, KEY_READ, &cur);
            if (had) { RegCloseKey(cur); ok = !RegRenameKey(list, sid.c_str(), aside.c_str()); }
            if (ok && RegRenameKey(list, bak.c_str(), sid.c_str())) {
                ok = false;
                if (had) RegRenameKey(list, aside.c_str(), sid.c_str());
            }
            if (ok) {
                DWORD zero = 0;
                RegSetKeyValueW(list, sid.c_str(), L"State", REG_DWORD, &zero, 4);
                RegSetKeyValueW(list, sid.c_str(), L"RefCount", REG_DWORD, &zero, 4);
                log(L"Przywrócono profil użytkownika " + user + L".");
            } else log(L"Nie udało się przywrócić profilu " + user + L".");
        }
    }
    RegCloseKey(list);
    return ok;
}

static bool repairProfiles(const WinInstall &w, const std::function<void(const std::wstring &)> &log) {
    if (w.online) return fixProfileKeys(L"SOFTWARE", w, log);
    // system, który nie jest uruchomiony: na chwilę ładujemy jego rejestr
    std::wstring out, key = L"PakerRepairSOFTWARE";
    if (run(L"reg.exe", L"load HKLM\\" + key + L" \"" + w.root + L"Windows\\System32\\config\\SOFTWARE\"", out)) { log(L"Nie można wczytać rejestru tego systemu."); return false; }
    bool ok = fixProfileKeys(key, w, log);
    if (run(L"reg.exe", L"unload HKLM\\" + key, out)) { log(L"Nie udało się zamknąć rejestru – uruchom komputer ponownie."); ok = false; }
    return ok;
}

// ---------------- sterowniki ----------------

static unsigned long long infTime(const WinInstall &w, const std::wstring &inf) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW((w.root + L"Windows\\INF\\" + inf).c_str(), GetFileExInfoStandard, &a)) return 0;
    return ((unsigned long long)a.ftCreationTime.dwHighDateTime << 32) | a.ftCreationTime.dwLowDateTime;
}

bool listDrivers(const WinInstall &w, std::vector<Driver> &list) {
    std::wstring out;
    if (run(L"Dism.exe", L"/English " + imageArg(w) + L" /Get-Drivers /Format:List", out)) return false;
    list = parseDrivers(out);
    for (auto &d : list) d.installed = infTime(w, d.published);
    std::sort(list.begin(), list.end(), [](const Driver &a, const Driver &b) { return a.installed > b.installed; });
    return true;
}

bool removeDriver(const WinInstall &w, const Driver &d, const std::function<void(const std::wstring &)> &log) {
    if (!sameInstall(w)) { log(L"Wybrana instalacja uległa zmianie – przerwano."); return false; }
    if (driverProtected(d)) { log(L"Tego sterownika nie usuwam – bez niego system może nie wystartować."); return false; }
    std::wstring out;
    int code = w.online ? run(L"pnputil.exe", L"/delete-driver " + d.published + L" /uninstall", out)
                        : run(L"Dism.exe", L"/English /Image:" + w.root + L" /Remove-Driver /Driver:" + d.published, out);
    log(tail(out));
    bool ok = code == 0 || code == 3010;
    if (!ok) log(L"Kod błędu: " + std::to_wstring(code));
    return ok;
}

// ---------------- kopia plików użytkownika ----------------

std::vector<std::wstring> userProfiles(const WinInstall &w) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((w.root + L"Users\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && !skipUser(fd.cFileName))
            out.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

std::vector<Target> backupTargets(const WinInstall &w) {
    std::vector<Target> out;
    for (auto &v : volumes()) {
        if (v.root.size() != 3 || v.disk < 0 || v.disk == w.disk || !v.readable || lower(v.root) == lower(w.root)) continue;
        if (inWinPE() && towupper(v.root[0]) == L'X') continue;
        ULARGE_INTEGER avail, total, freeb;
        if (GetDiskFreeSpaceExW(v.root.c_str(), &avail, &total, &freeb)) out.push_back({v.root, avail.QuadPart});
    }
    return out;
}

static unsigned long long treeSize(const std::wstring &dir, bool top) {
    unsigned long long sum = 0;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        std::wstring n = fd.cFileName;
        if (n == L"." || n == L".." || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT && fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (top && lower(n) == L"appdata") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) sum += treeSize(dir + L"\\" + n, false);
        else sum += ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return sum;
}

bool backupUser(const WinInstall &w, const std::wstring &user, const std::wstring &drive, const std::function<void(const std::wstring &)> &log) {
    if (!sameInstall(w)) { log(L"Wybrana instalacja uległa zmianie – przerwano."); return false; }
    bool known = false, target = false;
    for (auto &u : userProfiles(w)) known |= lower(u) == lower(user);
    unsigned long long space = 0;
    for (auto &t : backupTargets(w)) if (lower(t.root) == lower(drive)) { target = true; space = t.free; }
    if (!known || !target) { log(L"Nie ma takiego użytkownika albo dysku docelowego."); return false; }
    std::wstring src = w.root + L"Users\\" + user;
    log(L"Liczę rozmiar plików…");
    unsigned long long need = treeSize(src, true);
    log(L"Do skopiowania: " + sizeText(need) + L", wolne na dysku " + drive.substr(0, 2) + L" " + sizeText(space));
    if (need + 100000000ULL > space) { log(L"Za mało miejsca – nic nie skopiowano."); return false; }
    std::wstring base = drive + L"KopiaPaker", dest = base + L"\\" + user + L"-" + stamp(), out;
    CreateDirectoryW(base.c_str(), NULL);
    DWORD baseAttr = GetFileAttributesW(base.c_str());
    DWORD srcAttr = GetFileAttributesW(src.c_str());
    DWORD usersAttr = GetFileAttributesW((w.root + L"Users").c_str());
    auto plainDir = [](DWORD attr) { return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) && !(attr & FILE_ATTRIBUTE_REPARSE_POINT); };
    if (!plainDir(baseAttr) || !plainDir(srcAttr) || !plainDir(usersAttr)) {
        log(L"Folder źródłowy lub docelowy jest niedostępny albo przekierowany – przerwano."); return false;
    }
    if (!CreateDirectoryW(dest.c_str(), NULL)) { log(L"Nie można utworzyć folderu na dysku docelowym."); return false; }
    log(L"Kopiuję do " + dest + L" (to może długo potrwać)…");
    // /XJ: bez dowiązań (inaczej pętle w profilu); AppData to ustawienia programów, nie dokumenty
    int code = run(L"robocopy.exe", L"\"" + src + L"\" \"" + dest + L"\" /E /XJ /R:1 /W:1 /NP /NFL /NDL /XD \"" + src + L"\\AppData\" /UNILOG:\"" + dest + L"-dziennik.txt\"", out);
    bool ok = code >= 0 && code < 8;
    log(ok ? L"Kopia gotowa: " + dest : L"Część plików się nie skopiowała – szczegóły w " + dest + L"-dziennik.txt");
    return ok;
}

bool restorePoint() {
#pragma pack(push, 1)
    struct InfoP { DWORD event, type; INT64 seq; WCHAR text[256]; };
    struct Status { DWORD status; INT64 seq; };
#pragma pack(pop)
    typedef BOOL(WINAPI * F)(InfoP *, Status *);
    HMODULE m = LoadLibraryExW(L"srclient.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!m) return false;
    F f = (F)(void *)GetProcAddress(m, "SRSetRestorePointW"); InfoP i = {100 /* BEGIN_SYSTEM_CHANGE */, 12 /* MODIFY_SETTINGS */, 0, L"System Repair by Paker"}; Status s = {};
    bool ok = f && f(&i, &s) && s.status == ERROR_SUCCESS; if (ok) { i.event = 101; i.seq = s.seq; f(&i, &s); } FreeLibrary(m); return ok;
}
