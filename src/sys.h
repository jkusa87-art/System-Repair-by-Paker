// Część zależna od Windows: odczyt stanu systemu i tworzenie pendrive'a.
#pragma once
#include "core.h"
#include <functional>

bool inWinPE();
std::vector<Finding> diagnose(const std::function<void(const std::wstring &)> &step);
std::vector<UsbDisk> usbDisks();
std::wstring findWinreWim();
// Zwraca pusty napis po powodzeniu, inaczej opis błędu.
std::wstring makeUsb(const UsbDisk &d, const std::wstring &wim, const std::function<void(const std::wstring &)> &step);
// Próba dla automatu: obraz i BCD powstają w folderze, żaden dysk nie jest ruszany.
std::wstring testMedia(const std::wstring &wim, const std::wstring &dir, const std::function<void(const std::wstring &)> &step);
bool writeUtf8(const std::wstring &path, const std::wstring &text);
std::wstring saveToRescueStick(const std::wstring &text);
