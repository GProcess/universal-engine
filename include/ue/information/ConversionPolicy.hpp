#pragma once

namespace ue::information
{
    struct SConversionPolicy
    {
        bool AllowLossy = false;
        bool RequireReversible = false;
        bool RequireSourceValidation = false;
        bool RequireTargetValidation = false;
    };
} // namespace ue::information
