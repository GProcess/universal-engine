#pragma once
#include "Discovery.hpp"

namespace ue::host
{
    // Private application entry point. The deployment supplies the inventory.
    int RunHost(int argc, std::filesystem::path::value_type* argv[],
                std::span<const SProfile> profiles) noexcept;
} // namespace ue::host
