#include <cassert>
#include <cstdio>
#include "../src/core.h"

int main() {
    std::wstring bcd = L"Windows Boot Manager\r\n--------------------\r\nidentifier {bootmgr}\r\ndevice                  partition=\\Device\\HarddiskVolume1\r\npath                    \\EFI\\Microsoft\\Boot\\bootmgfw.efi\r\n\r\nModuł ładujący\r\n-------------------\r\ndevice                  partition=C:\r\npath                    \\Windows\\system32\\winload.efi\r\nosdevice                partition=C:\r\n";
    std::vector<Finding> f;
    checkBcd(bcd, 0, f); assert(f.back().level == OK);
    std::wstring broken = bcd;
    broken.replace(broken.find(L"partition=C:"), 12, L"unknown");
    checkBcd(broken, 0, f); assert(f.back().level == BAD);
    checkBcd(L"", 0, f); assert(f.back().level == BAD);
    checkBcd(bcd, 1, f); assert(f.back().level == BAD);
    checkDism(L"No component store corruption detected.", 0, L"C:", f); assert(f.back().level == OK);
    checkDism(L"The component store is repairable.", 0, L"C:", f); assert(f.back().level == WARN);
    checkDism(L"The component store cannot be repaired.", 0, L"C:", f); assert(f.back().level == BAD);
    checkDism(L"Error: 87", 87, L"C:", f); assert(f.back().level == INFO);

    std::wstring why;
    UsbDisk d{2, 16000000000ULL, true, false, false, L"Kingston", L"X"};
    assert(usbAllowed(d, why));
    UsbDisk x = d; x.usb = false; assert(!usbAllowed(x, why));
    x = d; x.system = true; assert(!usbAllowed(x, why));
    x = d; x.hasWindows = true; assert(!usbAllowed(x, why));
    x = d; x.size = 1000000000ULL; assert(!usbAllowed(x, why));
    x = d; x.size = 1000000000000ULL; assert(!usbAllowed(x, why));
    std::wstring s = diskpartScript(d, L'Z');
    assert(s.rfind(L"select disk 2\r\nclean", 0) == 0 && s.find(L"size=") == std::wstring::npos && s.find(L"letter=Z") != std::wstring::npos);
    x = d; x.size = 64000000000ULL; assert(diskpartScript(x, L'Y').find(L"size=16000") != std::wstring::npos);
    assert(reportText(f, L"dziś").find(L"[BŁĄD]") != std::wstring::npos);
    puts("Testy OK");
}
