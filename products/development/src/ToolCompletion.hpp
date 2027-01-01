#pragma once

#include <ue/foundation/Result.hpp>

namespace ue::development::detail
{
    // Unknown or failed tree observations never establish collection.
    class ToolTreeObservation final
    {
    public:
        void Update(const TResult<bool>& empty) noexcept
        {
            Empty_ = empty.has_value() && *empty;
        }
        [[nodiscard]] bool Empty() const noexcept
        {
            return Empty_;
        }

    private:
        bool Empty_ = false;
    };

    [[nodiscard]] constexpr bool ToolCollected(bool created, bool rootExited, bool treeEmpty,
                                               bool stdoutResolved, bool stderrResolved,
                                               bool nativeStatusResolved) noexcept
    {
        return !created || (rootExited && treeEmpty && stdoutResolved && stderrResolved &&
                            nativeStatusResolved);
    }
} // namespace ue::development::detail
