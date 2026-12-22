#include "../src/connect_preview.h"
#include <iostream>
#include <stdexcept>
int main() {
    const std::uint64_t now=1800000000000ULL;
    const std::string id="0123456789abcdef0123456789abcdef";
    const std::string valid=R"({"version":1,"id":")"+id+R"(","source":"cleaner","target":"system-repair","kind":"system-issue","observedAt":1800000000000,"state":"observed","count":1})";
    unsigned checks=0;
    auto check=[&](bool ok){if(!ok) throw std::runtime_error("Connect receiver check failed");++checks;};
    auto p=parseCleanerPreview(valid,now);
    check(p&&p->id==id&&p->count==1&&p->observedAt==now);
    check(bool(parseCleanerPreview(valid,now+119999)));
    check(!parseCleanerPreview(valid,now+120000));
    check(!parseCleanerPreview(valid,now-1));
    check(!parseCleanerPreview(valid,9007199254740992ULL));
    auto reject=[&](std::string from,std::string to) {
        auto changed=valid; auto at=changed.find(from);
        if(at==std::string::npos) throw std::runtime_error("fixture error");
        changed.replace(at,from.size(),to); check(!parseCleanerPreview(changed,now));
    };
    reject("cleaner","security"); reject("system-repair","security");
    reject("system-issue","suspicious-file"); reject("observed\"","incomplete\"");
    reject("count\":1","count\":0"); reject("count\":1","count\":2");
    reject("version\":1","version\":2"); reject(id,"0123456789ABCDEF0123456789ABCDEF");
    reject(id,id+"0"); reject("1800000000000","01800000000000");
    reject("1800000000000","-1"); reject("1800000000000","1800000000000.0");
    reject("1800000000000","9007199254740992"); reject("1800000000000","1e12");
    reject("count\":1","count\":1,\"path\":\"C:/private\""); reject("count\":1","count\":1,\"count\":1");
    reject("version\":1","version\":1,\"version\":1"); reject("{","{ ");
    check(!parseCleanerPreview(valid+"\n",now)); check(!parseCleanerPreview(std::string(1025,'x'),now));
    check(!parseCleanerPreview("",now)); check(!parseCleanerPreview(valid.substr(0,valid.size()-1),now));
    std::cout<<"PASS: "<<checks<<" canonical Connect receiver checks\n";
}
