#pragma once

#include <ue/execution/Temporal.hpp>

#include <cstdint>
#include <filesystem>

// Test-only context; no native paths or grants cross the remote wire.
struct SIntegratedEffect
{
    std::filesystem::path Producer;
    std::filesystem::path Marker;
    std::filesystem::path Resource;
    ue::execution::Deadline Deadline;
};

void RunM06IntegratedEffect(const SIntegratedEffect& context, std::uint64_t input,
                            std::uint64_t& output);
