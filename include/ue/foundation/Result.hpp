#pragma once

#include <expected>
#include <system_error>

namespace ue
{
    template <typename ValueType> using TResult = std::expected<ValueType, std::error_code>;
} // namespace ue
