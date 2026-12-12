#pragma once

#include <universal/error.hpp>

#include <expected>

namespace universal {

/// Holds success with a value (or void), or an expected failure with an Error.
template <typename T>
using Result = std::expected<T, Error>;

} // namespace universal
