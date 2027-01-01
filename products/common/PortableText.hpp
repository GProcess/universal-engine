#pragma once

#include <cstddef>
#include <string_view>

namespace ue::product_detail
{
    [[nodiscard]] inline bool ValidUtf8(std::string_view text) noexcept
    {
        std::size_t index = 0;
        while (index < text.size())
        {
            const auto first = static_cast<unsigned char>(text[index++]);
            if (first < 0x80)
                continue;
            unsigned count = 0;
            unsigned value = 0;
            unsigned minimum = 0;
            if (first >= 0xc2 && first <= 0xdf)
            {
                count = 1;
                value = first & 0x1fU;
                minimum = 0x80;
            }
            else if (first >= 0xe0 && first <= 0xef)
            {
                count = 2;
                value = first & 0x0fU;
                minimum = 0x800;
            }
            else if (first >= 0xf0 && first <= 0xf4)
            {
                count = 3;
                value = first & 0x07U;
                minimum = 0x10000;
            }
            else
                return false;
            if (count > text.size() - index)
                return false;
            while (count != 0)
            {
                --count;
                const auto next = static_cast<unsigned char>(text[index++]);
                if ((next & 0xc0U) != 0x80U)
                    return false;
                value = (value << 6U) | (next & 0x3fU);
            }
            if (value < minimum || value > 0x10ffffU ||
                (value >= 0xd800U && value <= 0xdfffU))
                return false;
        }
        return true;
    }
} // namespace ue::product_detail
