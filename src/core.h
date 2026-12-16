// Czysta logika (bez WinAPI) – sprawdzana testami na każdym systemie.
#pragma once
#include <string>
#include <vector>
#include <cstdint>

enum Level { OK = 0, INFO = 1, WARN = 2, BAD = 3 };
struct Finding { Level level; std::wstring area, text, hint; };

struct BcdEntry { std::wstring device, osdevice, path, systemroot; };
struct UsbDisk { int number; uint64_t size; bool usb, system, hasWindows; std::wstring name, serial; };

std::wstring lower(std::wstring s);
std::vector<BcdEntry> parseBcd(const std::wstring &out);
void checkBcd(const std::wstring &out, int code, std::vector<Finding> &f);
void checkDism(const std::wstring &out, int code, const std::wstring &where, std::vector<Finding> &f);
bool usbAllowed(const UsbDisk &d, std::wstring &why);
std::wstring diskpartScript(const UsbDisk &d, wchar_t letter);
std::wstring sizeText(uint64_t bytes);
std::wstring reportText(const std::vector<Finding> &f, const std::wstring &when);
