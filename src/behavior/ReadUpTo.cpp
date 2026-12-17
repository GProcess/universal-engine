#include "ReadUpTo.hpp"

#include <ue/foundation/Error.hpp>

#include <expected>
#include <ios>
#include <istream>
#include <system_error>
#include <utility>

namespace ue::behavior
{
    TResult<std::size_t> ReadUpTo(std::istream& input, std::span<char> destination)
    {
        if (destination.empty())
        {
            return std::size_t{0};
        }

        if (!std::in_range<std::streamsize>(destination.size()))
        {
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }

        if (input.exceptions() != std::ios_base::goodbit)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (input.bad())
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        if (input.eof())
        {
            return std::size_t{0};
        }

        if (input.fail())
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        input.read(destination.data(), static_cast<std::streamsize>(destination.size()));

        if (input.bad() || (input.fail() && !input.eof()))
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return static_cast<std::size_t>(input.gcount());
    }
} // namespace ue::behavior
