#pragma once

#include <system_error>
#include <type_traits>

namespace ue
{
    enum class EErrorCode : int
    {
        None = 0,
        InvalidState = 1,
        AlreadyExists = 2,
        NotFound = 3,
        Ambiguous = 4
    };

    // The returned code references a category owned by the core.
    // The category must remain alive throughout every use of the code.
    [[nodiscard]] std::error_code make_error_code(EErrorCode code) noexcept;
} // namespace ue

namespace std
{
    template <> struct is_error_code_enum<ue::EErrorCode> : true_type
    {
    };
} // namespace std
