#pragma once

#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <string>
#include <string_view>

namespace ue::toolkit
{
    enum class EDiagnosticSeverity
    {
        Information,
        Warning,
        Error
    };

    struct SDiagnostic
    {
        EDiagnosticSeverity Severity;
        std::error_code Error;
        std::string Message;
        bool Truncated;
    };

    [[nodiscard]] TResult<SDiagnostic> MakeDiagnostic(EDiagnosticSeverity severity,
                                                      std::error_code error,
                                                      std::string_view message,
                                                      std::size_t limit) noexcept;
} // namespace ue::toolkit
