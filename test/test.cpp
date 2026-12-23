#include "../src/banners.h"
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
    UsbDisk d{2, 16000000000ULL, true, false, false, L"Kingston", L"X", true, false};
    assert(usbAllowed(d, why));
    UsbDisk x = d; x.usb = false; assert(!usbAllowed(x, why));
    x = d; x.system = true; assert(!usbAllowed(x, why));
    x = d; x.hasWindows = true; assert(!usbAllowed(x, why));
    x = d; x.size = 1000000000ULL; assert(!usbAllowed(x, why));
    x = d; x.size = 1000000000000ULL; assert(!usbAllowed(x, why));
    x = d; x.serial.clear(); assert(!usbAllowed(x, why) && !sameUsbDisk(d, x));
    x = d; x.layoutKnown = false; assert(!usbAllowed(x, why));
    x = d; x.protectedLayout = true; assert(!usbAllowed(x, why));
    x = d; x.name = L"Other"; assert(!sameUsbDisk(d, x));
    x = d; x.serial = L"Y"; assert(!sameUsbDisk(d, x));
    assert(sameUsbDisk(d, d) && diskpartScript(d, L'C').empty());
    std::wstring s = diskpartScript(d, L'Z');
    assert(s.rfind(L"select disk 2\r\nclean", 0) == 0 && s.find(L"size=") == std::wstring::npos && s.find(L"letter=Z") != std::wstring::npos);
    x = d; x.size = 64000000000ULL; assert(diskpartScript(x, L'Y').find(L"size=16000") != std::wstring::npos);
    assert(reportText(f, L"dziś").find(L"[BŁĄD]") != std::wstring::npos);
    std::wstring pk = L"Package Identity : Old~1\r\nState : Installed\r\nRelease Type : Security Update\r\nInstall Time : 11/3/2026 9:00 PM\r\n\r\n"
                      L"Package Identity : New~2\r\nState : Installed\r\nRelease Type : Update\r\nInstall Time : 12/1/2026 8:00 AM\r\n\r\n"
                      L"Package Identity : Lang~3\r\nState : Installed\r\nRelease Type : Language Pack\r\nInstall Time : 12/9/2026 8:00 AM\r\n\r\n"
                      L"Package Identity : Package_for_ServicingStack~4\r\nState : Installed\r\nRelease Type : Update\r\nInstall Time : 12/9/2026 8:00 AM\r\n";
    assert(parsePackages(pk).size() == 4 && latestUpdate(parsePackages(pk)) == L"New~2");
    assert(latestUpdate(parsePackages(L"")).empty());
    auto oem = [](const std::string &r) { return std::wstring(r.begin(), r.end()); };
    assert(decodeOutput(std::string("O\0K\0 \0d\0o\0", 10), oem) == L"OK do");
    assert(decodeOutput("zwykly tekst", oem) == L"zwykly tekst");
    assert(pickBootPart({{0, true, false}, {1, true, false}}, 1, true) == 1);
    assert(pickBootPart({{0, true, false}}, 1, true) == -1);
    assert(pickBootPart({{0, true, false}, {2, true, false}}, 1, true) == -1);
    assert(pickBootPart({{1, true, false}, {1, true, false}}, 1, true) == -1);
    assert(pickBootPart({{-1, true, false}}, -1, true) == -1);
    assert(pickBootPart({{0, false, true}}, 0, true) == -1 && pickBootPart({{0, false, true}}, 0, false) == 0);
    std::wstring dr = L"Published Name : oem3.inf\r\nOriginal File Name : nv.inf\r\nClass Name : Display\r\nProvider Name : NVIDIA\r\nVersion : 1.2\r\n\r\n"
                      L"Published Name : oem4.inf\r\nClass Name : SCSIAdapter\r\n\r\nPublished Name : oem5.inf & del\r\n";
    auto list = parseDrivers(dr);
    assert(list.size() == 2 && list[0].published == L"oem3.inf" && !driverProtected(list[0]) && driverProtected(list[1]));
    assert(skipUser(L"Public") && skipUser(L"Default User") && !skipUser(L"Jan"));
    std::vector<Banner> ads;
    assert(parseBanners(R"({"banners":[{"id":"system-repair","title":"ja"},{"id":"a","platforms":["web"]},
        {"id":"b","title":"B ł","text":{"pl":"zażółć","en":"x"},"url":"https://example.com/","icon":"banner/b.png",
         "image":"https://zle.example/x.png","platforms":["windows"],"nowe":[1,true,null]}]})", "windows", "system-repair", ads));
    assert(ads.size() == 1 && ads[0].title == "B \xc5\x82" && ads[0].text == "za\xc5\xbc\xc3\xb3\xc5\x82\xc4\x87");
    assert(ads[0].icon == "banner/b.png" && ads[0].image.empty() && ads[0].url == "https://example.com/");
    assert(parseBanners(R"({"banners":[]})", "windows", "x", ads) && ads.empty());
    assert(!parseBanners("<html>", "windows", "x", ads) && !parseBanners(R"({"banners":[{)", "windows", "x", ads));
    assert(cacheName("banner/../a.png") == "banner_.._a.png");
    // przycisk „Napraw” przy wyniku diagnozy
    assert(fixFor({BAD, L"Rozruch", L"x", L"Odbuduj rozruch (bcdboot)."}) == A_BOOT);
    assert(fixFor({WARN, L"Aktualizacje", L"C: magazyn składników uszkodzony, da się naprawić.", L""}) == A_DISM);
    assert(fixFor({BAD, L"Aktualizacje", L"C: magazyn składników uszkodzony i nie do naprawy.", L""}) == -1);
    assert(fixFor({OK, L"Rozruch", L"bcdboot", L""}) == -1);
    puts("Testy OK");
}
