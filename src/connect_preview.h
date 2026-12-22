#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// Prototype receiver for the canonical Cleaner -> System Repair handoff.
// A parsed observation is NOT proof of sender identity, permission or a diagnosis.
struct ConnectPreview {
    std::string id;
    std::uint64_t observedAt;
    unsigned count;
};
std::optional<ConnectPreview> parseCleanerPreview(std::string_view wire, std::uint64_t now);
