#pragma once

#include "PortableText.hpp"

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace ue::development::detail
{
    inline constexpr std::size_t MaximumToolEntries = 128;
    inline constexpr std::size_t MaximumToolTextBytes = 16384;

    struct SToolEnvironmentEntry
    {
        std::string Name;
        std::string Value;
    };

    [[nodiscard]] inline char FoldEnvironmentName(char value) noexcept
    {
        return value >= 'a' && value <= 'z' ? static_cast<char>(value - 'a' + 'A') : value;
    }

    [[nodiscard]] inline bool ValidEnvironmentName(std::string_view name) noexcept
    {
        if (name.empty())
            return false;
        for (std::size_t index = 0; index < name.size(); ++index)
        {
            const auto value = FoldEnvironmentName(name[index]);
            if (!(value >= 'A' && value <= 'Z') && value != '_' &&
                !(index != 0 && value >= '0' && value <= '9'))
                return false;
        }
        return true;
    }

    [[nodiscard]] inline bool SameEnvironmentName(std::string_view left,
                                                   std::string_view right) noexcept
    {
        if (left.size() != right.size())
            return false;
        for (std::size_t index = 0; index < left.size(); ++index)
            if (FoldEnvironmentName(left[index]) != FoldEnvironmentName(right[index]))
                return false;
        return true;
    }

    [[nodiscard]] inline bool LocalAbsoluteToolPath(const std::filesystem::path& path)
    {
        if (!path.is_absolute())
            return false;
#if defined(_WIN32)
        const auto& text = path.native();
        return text.size() >= 3 && text[1] == L':' &&
               ((text[0] >= L'A' && text[0] <= L'Z') || (text[0] >= L'a' && text[0] <= L'z')) &&
               text.find(L':', 2) == std::wstring::npos &&
               text.find(L'"') == std::wstring::npos;
#else
        return true;
#endif
    }

    // Lexical precondition only: no filesystem access, authority or trust proof.
    // Native conversion may throw; the owning admission boundary translates it.
    [[nodiscard]] inline bool ValidToolInvocationText(
        const std::filesystem::path& executable, const std::filesystem::path& workingDirectory,
        std::span<const std::string> arguments, std::span<const SToolEnvironmentEntry> environment)
    {
        if (arguments.size() > MaximumToolEntries || environment.size() > MaximumToolEntries)
            return false;
        std::size_t remaining = MaximumToolTextBytes;
        const auto accept = [&remaining](std::string_view text)
        {
            if (text.size() >= remaining || text.find('\0') != text.npos ||
                !product_detail::ValidUtf8(text))
                return false;
            remaining -= text.size() + 1;
            return true;
        };
        for (const auto* path : {&executable, &workingDirectory})
        {
            if (path->native().size() >= remaining || !LocalAbsoluteToolPath(*path))
                return false;
            const auto bytes = path->u8string();
            if (!accept({reinterpret_cast<const char*>(bytes.data()), bytes.size()}))
                return false;
        }
        for (const auto& argument : arguments)
            if (!accept(argument))
                return false;
        for (std::size_t index = 0; index < environment.size(); ++index)
        {
            const auto& entry = environment[index];
            if (!ValidEnvironmentName(entry.Name) || !accept(entry.Name) || !accept(entry.Value))
                return false;
            for (std::size_t prior = 0; prior < index; ++prior)
                if (SameEnvironmentName(entry.Name, environment[prior].Name))
                    return false;
        }
        return true;
    }
} // namespace ue::development::detail
