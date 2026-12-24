#pragma once

#include <cstdint>
#include <string_view>

namespace ue::examples::m07
{
    // Scalar must come from an observed native invocation with its owner
    // and publication lease held by the caller throughout this operation.
    void Run(std::uint64_t scalar, bool adversarial, bool fixed, std::string_view label);
} // namespace ue::examples::m07
