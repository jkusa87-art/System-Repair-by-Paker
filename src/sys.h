// Część zależna od Windows: odczyt stanu systemu i tworzenie pendrive'a.
#pragma once
#include "core.h"
#include <functional>

bool inWinPE();
std::vector<Finding> diagnose(const std::function<void(const std::wstring &)> &step);
struct WinInstall { std::wstring root, name; int disk; bool online; };
std::vector<WinInstall> installs();
// Opis tego, co zostanie zrobione (np. nazwa odinstalowywanej poprawki); puste = nie da się, powód w why.
std::wstring planAction(Action a, const WinInstall &w, std::wstring &why);
bool runAction(Action a, const WinInstall &w, const std::wstring &plan, const std::function<void(const std::wstring &)> &log);
std::vector<UsbDisk> usbDisks();
std::wstring findWinreWim();
// Zwraca pusty napis po powodzeniu, inaczej opis błędu.
std::wstring makeUsb(const UsbDisk &d, const std::wstring &wim, const std::function<void(const std::wstring &)> &step);
// Próba dla automatu: obraz i BCD powstają w folderze, żaden dysk nie jest ruszany.
std::wstring testMedia(const std::wstring &wim, const std::wstring &dir, const std::function<void(const std::wstring &)> &step);
bool writeUtf8(const std::wstring &path, const std::wstring &text);
std::wstring saveToRescueStick(const std::wstring &text);
