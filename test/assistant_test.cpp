#include "../src/assistant.h"
#include <cassert>
#include <cstdio>
int main() {
    std::vector<Finding> f{{INFO,L"System",L"boot mode",L""},{WARN,L"Update",L"pending",L"review"},{BAD,L"Boot",L"BCD",L"review"},{OK,L"System",L"WinRE",L""}};
    auto x = summarizeDiagnosis(f,true,false);
    assert(x.available && !x.demo && x.ok==1 && x.info==1 && x.warning==1 && x.error==1);
    assert((x.priority==std::vector<std::size_t>{2,1}));
    assert(!summarizeDiagnosis(f,false,false).available);
    assert(!summarizeDiagnosis({},true,false).available);
    assert(summarizeDiagnosis(f,true,true).demo);
    assert(!summarizeDiagnosis({{static_cast<Level>(99),L"",L"",L""}},true,false).available);
    assert(summarizeDiagnosis({f.front()},true,false).priority.empty());
    std::vector<Finding> many(40,f[1]); many.push_back(f[2]);
    x = summarizeDiagnosis(many,true,false);
    assert(x.priority.size()==30 && x.priority.front()==40 && x.warning==40 && x.error==1);
    assert(f[2].text==L"BCD" && f[2].hint==L"review");
    puts("PASS: assistant diagnostic snapshot, no IO, priority, demo, missing and capped results");
}
