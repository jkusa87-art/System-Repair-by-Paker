// Test-only subprocess. Do not ship or use as an installed application endpoint.
#include "../src/connect_preview.h"
#include <chrono>
#include <iostream>
int main() {
    std::string wire;
    char c;
    while (std::cin.get(c)) {
        if(wire.size()>=1024) return 1;
        wire.push_back(c);
    }
    const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    if(now<0 || !std::cin.eof()) return 1;
    auto p=parseCleanerPreview(wire,static_cast<std::uint64_t>(now));
    if(!p) return 1;
    // ACK only acknowledges receipt of a parsed preview, never scan/repair or UI display.
    std::cout<<"{\"id\":\""<<p->id<<"\",\"status\":\"previewed\"}";
}
