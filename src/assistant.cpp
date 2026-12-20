#include "assistant.h"
AssistantSummary summarizeDiagnosis(const std::vector<Finding>& findings, bool complete, bool demo) {
    AssistantSummary s;
    s.demo = demo;
    if (!complete || findings.empty()) return s;
    for (const auto& f : findings) {
        switch (f.level) {
            case OK: ++s.ok; break;
            case INFO: ++s.info; break;
            case WARN: ++s.warning; break;
            case BAD: ++s.error; break;
            default: return AssistantSummary{};
        }
    }
    s.available = true;
    // Present existing warnings and errors, never invent a repair or execute a command.
    for (auto level : {BAD, WARN})
        for (std::size_t i = 0; i < findings.size() && s.priority.size() < 30; ++i)
            if (findings[i].level == level) s.priority.push_back(i);
    return s;
}
