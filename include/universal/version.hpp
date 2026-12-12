#pragma once

#include <string_view>

namespace universal {

/// Returns the version of the linked Universal Engine library.
/// The immutable view has static lifetime and may be read concurrently.
[[nodiscard]] std::string_view version() noexcept;

} // namespace universal
