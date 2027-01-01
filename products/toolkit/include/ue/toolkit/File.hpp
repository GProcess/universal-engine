#pragma once

#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <span>
#include <vector>

namespace ue::toolkit
{
    using ReadCallback = TResult<std::size_t> (*)(void*, std::span<std::byte>) noexcept;

    // Caller owns and admits the readable source. Zero means permanent EOF.
    [[nodiscard]] TResult<std::vector<std::byte>> ReadBounded(ReadCallback read, void* context,
                                                              std::size_t limit) noexcept;
} // namespace ue::toolkit
