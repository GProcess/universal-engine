#pragma once

#include <cstdint>

namespace ue
{
    struct SVersion
    {
        std::uint32_t Major = 0;
        std::uint32_t Minor = 0;
        std::uint32_t Patch = 0;
    };

    [[nodiscard]] SVersion GetVersion() noexcept;
} // namespace ue
