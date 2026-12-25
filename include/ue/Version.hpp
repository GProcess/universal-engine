#pragma once

#include <cstdint>
#include <string_view>

namespace ue
{
    struct SVersion
    {
        std::uint32_t Major = 0;
        std::uint32_t Minor = 0;
        std::uint32_t Patch = 0;
    };

    [[nodiscard]] SVersion GetVersion() noexcept;

    // Immutable complete release identity; the backing storage has static lifetime.
    [[nodiscard]] std::string_view GetVersionString() noexcept;
} // namespace ue
