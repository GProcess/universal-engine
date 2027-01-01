#include <ue/toolkit/Diagnostic.hpp>
#include <ue/toolkit/File.hpp>
#include <ue/toolkit/Path.hpp>
#include <ue/toolkit/Text.hpp>

#include "PortablePath.hpp"
#include "PortableText.hpp"

#include <algorithm>
#include <array>
#include <new>
#include <stdexcept>

namespace ue::toolkit
{
    bool IsValidUtf8(std::string_view text) noexcept
    {
        return product_detail::ValidUtf8(text);
    }

    TResult<void> ValidatePathComponent(std::string_view text) noexcept
    {
        return product_detail::ValidateComponent(text);
    }

    TResult<void> ValidateRelativeFilePath(std::string_view text) noexcept
    {
        return product_detail::ValidateRelativePath(text);
    }

    TResult<std::vector<std::byte>> ReadBounded(ReadCallback read, void* context,
                                                std::size_t limit) noexcept
    {
        if (!read)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        try
        {
            std::vector<std::byte> bytes;
            if (limit > bytes.max_size())
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            std::array<std::byte, 4096> buffer{};
            for (;;)
            {
                const auto remaining = limit - bytes.size();
                const auto offered =
                    remaining == 0 ? std::size_t{1} : std::min(buffer.size(), remaining);
                const auto result = read(context, std::span{buffer}.first(offered));
                if (!result)
                    return std::unexpected(result.error());
                if (*result > offered)
                    return std::unexpected(std::make_error_code(std::errc::protocol_error));
                if (*result == 0)
                    return bytes;
                if (*result > remaining)
                    return std::unexpected(std::make_error_code(std::errc::file_too_large));
                const auto chunk = std::span{buffer}.first(*result);
                bytes.insert(bytes.end(), chunk.begin(), chunk.end());
            }
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (const std::length_error&)
        {
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }
    }

    TResult<SDiagnostic> MakeDiagnostic(EDiagnosticSeverity severity, std::error_code error,
                                        std::string_view message, std::size_t limit) noexcept
    {
        if (limit > 4096 ||
            (severity != EDiagnosticSeverity::Information &&
             severity != EDiagnosticSeverity::Warning && severity != EDiagnosticSeverity::Error) ||
            !IsValidUtf8(message))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));

        auto count = std::min(limit, message.size());
        while (count < message.size() &&
               (static_cast<unsigned char>(message[count]) & 0xc0U) == 0x80U)
            --count;
        try
        {
            return SDiagnostic{severity, error, std::string{message.substr(0, count)},
                               count != message.size()};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }
} // namespace ue::toolkit
