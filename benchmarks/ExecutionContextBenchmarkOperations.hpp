#pragma once

#include <ue/execution/ExecutionContextView.hpp>

#include <cstdint>

namespace ue::benchmarks
{
    struct SContextInput
    {
        information::ValueView Information;
        authority::AuthorityScopeView Parent;
        authority::AuthorityScopeView Selected;
    };

    using TContextRun = std::uint64_t (*)(const SContextInput&) noexcept;

    [[nodiscard]] std::uint64_t NativeForward(const SContextInput& input) noexcept;
    [[nodiscard]] std::uint64_t ContextForward(const SContextInput& input) noexcept;
    [[nodiscard]] std::uint64_t NativeRestrict(const SContextInput& input) noexcept;
    [[nodiscard]] std::uint64_t ContextRestrict(const SContextInput& input) noexcept;
} // namespace ue::benchmarks
