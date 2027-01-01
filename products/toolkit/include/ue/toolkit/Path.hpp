#pragma once

#include <ue/foundation/Result.hpp>

#include <string_view>

namespace ue::toolkit
{
    // Lexical portable profile only. Success is not filesystem authority.
    [[nodiscard]] TResult<void> ValidatePathComponent(std::string_view text) noexcept;
    [[nodiscard]] TResult<void> ValidateRelativeFilePath(std::string_view text) noexcept;
} // namespace ue::toolkit
