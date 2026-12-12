#pragma once

#include <universal/system_provider.hpp>

#include <memory>

namespace universal {

/// Creates an owned provider without sampling or activating any system source.
/// Available when linked against Universal::SystemNative. Successful results are non-null.
/// Recoverable allocation failure returns resource_exhausted.
/// Windows and Linux x64 only. Serialize reads and authorize each local effect.
/// Reads use process privileges and can reveal identifying information.
[[nodiscard]] Result<std::unique_ptr<SystemProvider>> make_native_system_provider();

} // namespace universal
