#pragma once

#include "ToolAdmission.hpp"

#include <ue/development/Workspace.hpp>

namespace ue::development::detail
{
    // Only host decisions are supplied by the caller. Native evidence is
    // obtained internally from the actual workspace and approved provider.
    struct SNativeToolPolicy
    {
        void* Context = nullptr;
        ToolAdmissionCheck Trust = nullptr;
        ToolAdmissionCheck Environment = nullptr;
        ToolAdmissionCheck Authorize = nullptr;
    };

    [[nodiscard]] TResult<PreparedToolRequest>
    PrepareNativeTool(SToolRequest request, const Workspace& workspace,
                      SNativeToolPolicy policy) noexcept;

    // Consumes the preparation on success and failure. The supervisor must
    // complete its native resource preparation before invoking this gate,
    // then create the process immediately under the admitted conditions.
    [[nodiscard]] TResult<std::unique_ptr<const SToolRequest>>
    ConsumeNativeTool(PreparedToolRequest prepared, const Workspace& workspace,
                      SNativeToolPolicy policy) noexcept;
} // namespace ue::development::detail
