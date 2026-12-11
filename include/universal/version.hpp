#pragma once

#include <string_view>

namespace universal {

/// Returns the version of the linked Universal Engine library.
[[nodiscard]] std::string_view version() noexcept;

} // namespace universal
