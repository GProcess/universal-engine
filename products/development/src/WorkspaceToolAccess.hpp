#pragma once

#include <ue/development/Workspace.hpp>

namespace ue::development::detail
{
    // Internal native evidence for Development tool admission. Externally
    // serialized with the workspace. A success is not authority to execute:
    // the supervisor must also verify current tool trust, effect permissions
    // and stable namespace immediately before creation.
    class WorkspaceToolAccess final
    {
    public:
        [[nodiscard]] static TResult<void> Verify(
            const Workspace& workspace, std::uint64_t incarnation,
            const std::filesystem::path& workingDirectory) noexcept;
    };
} // namespace ue::development::detail
