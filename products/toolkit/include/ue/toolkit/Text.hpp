#pragma once

#include <string_view>

namespace ue::toolkit
{
    // Embedded NUL is valid UTF-8; consuming grammars decide whether it is allowed.
    [[nodiscard]] bool IsValidUtf8(std::string_view text) noexcept;
} // namespace ue::toolkit
