#pragma once
#include "BoundedSelection.hpp"
#include "Discovery.hpp"

namespace ue::host
{
    // Private application entry point. The deployment supplies the inventory.
    int RunHost(int argc, std::filesystem::path::value_type* argv[],
                std::span<const SProfile> profiles,
                std::span<const SBoundedProfile> bounded = {}) noexcept;
} // namespace ue::host
