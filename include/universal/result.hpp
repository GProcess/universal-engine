#pragma once

#include <universal/error.hpp>

#include <expected>

namespace universal {

/// Holds success with a value (or void), or an expected failure with an Error.
/// Check the active branch before dereferencing. Partial success belongs in T.
/// Copy and move guarantees depend on T and Error. Borrowed members expire with their owner.
template <typename T>
using Result = std::expected<T, Error>;

} // namespace universal
