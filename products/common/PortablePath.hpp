#pragma once

#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <string_view>

namespace ue::product_detail
{
    [[nodiscard]] constexpr char FoldAscii(char value) noexcept
    {
        return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
    }

    [[nodiscard]] inline bool EqualFolded(std::string_view left, std::string_view right) noexcept
    {
        if (left.size() != right.size())
            return false;
        for (std::size_t index = 0; index < left.size(); ++index)
        {
            if (FoldAscii(left[index]) != FoldAscii(right[index]))
                return false;
        }
        return true;
    }

    [[nodiscard]] inline bool PathCollision(std::string_view left, std::string_view right) noexcept
    {
        if (left.size() > right.size())
        {
            const auto swap = left;
            left = right;
            right = swap;
        }
        return EqualFolded(left, right.substr(0, left.size())) &&
               (left.size() == right.size() || right[left.size()] == '/');
    }

    [[nodiscard]] inline TResult<void> ValidateComponent(std::string_view text) noexcept
    {
        if (text.size() > 127)
            return std::unexpected(std::make_error_code(std::errc::filename_too_long));
        if (text.empty() || text.front() == '.' || text.back() == '.')
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        for (const char value : text)
        {
            const auto lower = FoldAscii(value);
            if (!(lower >= 'a' && lower <= 'z') && !(value >= '0' && value <= '9') &&
                value != '_' && value != '-' && value != '.')
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }
        const auto stem = text.substr(0, text.find('.'));
        if (EqualFolded(stem, "con") || EqualFolded(stem, "prn") ||
            EqualFolded(stem, "aux") || EqualFolded(stem, "nul") ||
            (stem.size() == 4 && (EqualFolded(stem.substr(0, 3), "com") ||
                                  EqualFolded(stem.substr(0, 3), "lpt")) &&
             stem[3] >= '0' && stem[3] <= '9'))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return {};
    }

    [[nodiscard]] inline TResult<void> ValidateRelativePath(std::string_view text) noexcept
    {
        if (text.size() > 1024)
            return std::unexpected(std::make_error_code(std::errc::filename_too_long));
        std::size_t components = 0;
        for (;;)
        {
            if (++components > 32)
                return std::unexpected(std::make_error_code(std::errc::filename_too_long));
            const auto slash = text.find('/');
            const auto valid = ValidateComponent(text.substr(0, slash));
            if (!valid)
                return valid;
            if (slash == text.npos)
                return {};
            text.remove_prefix(slash + 1);
        }
    }
} // namespace ue::product_detail
