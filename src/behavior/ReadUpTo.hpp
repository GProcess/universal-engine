#pragma once

#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <iosfwd>
#include <span>

namespace ue::behavior
{
    [[nodiscard]] TResult<std::size_t> ReadUpTo(std::istream& input, std::span<char> destination);
} // namespace ue::behavior
