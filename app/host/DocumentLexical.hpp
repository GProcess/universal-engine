#pragma once

#include <ue/Version.hpp>

#include <charconv>
#include <initializer_list>
#include <string_view>
#include <system_error>
#include <utility>

namespace ue::host::detail
{
    template <typename T> bool Decimal(std::string_view text, T& value) noexcept
    {
        if (text.empty() || (text.size() > 1 && text.front() == '0'))
            return false;
        const auto* end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        return result.ec == std::errc{} && result.ptr == end;
    }

    inline bool Version(std::string_view text, SVersion& version) noexcept
    {
        for (auto* part : {&version.Major, &version.Minor})
        {
            const auto dot = text.find('.');
            if (dot == text.npos || !Decimal(text.substr(0, dot), *part))
                return false;
            text.remove_prefix(dot + 1);
        }
        return Decimal(text, version.Patch);
    }

    template <typename Id> bool Identifier(std::string_view text, Id& target)
    {
        if (text.size() > 127)
            return false;
        auto id = Id::Parse(text);
        if (!id)
            return false;
        target = std::move(*id);
        return true;
    }
} // namespace ue::host::detail
