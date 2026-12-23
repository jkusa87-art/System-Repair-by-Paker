// Czysta logika (bez WinAPI) – sprawdzana testami na każdym systemie.
#pragma once
#include <string>
#include <vector>
#include <cstdint>

enum Level { OK = 0, INFO = 1, WARN = 2, BAD = 3 };
struct Finding { Level level; std::wstring area, text, hint; };

struct BcdEntry { std::wstring device, osdevice, path, systemroot; };
struct UsbDisk { int number; uint64_t size; bool usb, system, hasWindows; std::wstring name, serial; bool layoutKnown = false, protectedLayout = false; };

std::wstring lower(std::wstring s);
std::vector<BcdEntry> parseBcd(const std::wstring &out);
void checkBcd(const std::wstring &out, int code, std::vector<Finding> &f);
void checkDism(const std::wstring &out, int code, const std::wstring &where, std::vector<Finding> &f);
bool usbAllowed(const UsbDisk &d, std::wstring &why);
bool sameUsbDisk(const UsbDisk &selected, const UsbDisk &now);
std::wstring diskpartScript(const UsbDisk &d, wchar_t letter);
std::wstring sizeText(uint64_t bytes);
// Naprawy
enum Action { A_CHKDSK, A_DISM, A_SFC, A_BOOT, A_WU, A_PROFILE, A_REVERT, A_UNINSTALL, A_COUNT };
struct ActionInfo { const wchar_t *cli, *title; bool online, offline; };
extern const ActionInfo ACTIONS[A_COUNT];
int fixFor(const Finding &f); // naprawa pasująca do wyniku diagnozy albo -1
struct Package { std::wstring name, type, state; long long when; };
std::vector<Package> parsePackages(const std::wstring &dismOut);
std::wstring latestUpdate(const std::vector<Package> &p);
std::wstring decodeOutput(const std::string &raw, std::wstring (*oem)(const std::string &));
struct BootPart { int disk; bool esp, active; };
int pickBootPart(const std::vector<BootPart> &parts, int windowsDisk, bool uefi);
// Sterowniki i kopia plików
struct Driver { std::wstring published, original, cls, provider, version; unsigned long long installed; };
std::vector<Driver> parseDrivers(const std::wstring &dismOut);
bool driverProtected(const Driver &d);
bool skipUser(const std::wstring &name);
std::wstring reportText(const std::vector<Finding> &f, const std::wstring &when);
