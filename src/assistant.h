#pragma once
#include "core.h"
#include <cstddef>

// Pure, read-only view over the diagnostic snapshot. No WinAPI, action callback or IO.
struct AssistantSummary {
    std::size_t ok = 0, info = 0, warning = 0, error = 0;
    bool available = false, demo = false;
    std::vector<std::size_t> priority;
};
AssistantSummary summarizeDiagnosis(const std::vector<Finding>& findings, bool complete, bool demo);
