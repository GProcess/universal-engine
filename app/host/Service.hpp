#pragma once

#include <filesystem>

namespace ue::host
{
    enum class EServiceState
    {
        Starting,
        Ready,
        Stopping,
        Stopped,
        Failed
    };

    // The native adapter owns the notification and stop-wait resources.
    // These callbacks are synchronous and borrowed for the service run.
    struct SServiceAdapter
    {
        void* Context;
        bool (*Authorize)(void*) noexcept;
        bool (*Report)(void*, EServiceState) noexcept;
        bool (*WaitForStop)(void*) noexcept;
    };

    [[nodiscard]] bool RunServiceLifecycle(const std::filesystem::path::value_type* config,
                                           const SServiceAdapter& adapter) noexcept;

    // Standalone process entry only. No installation or registration.
    [[nodiscard]] bool RunNativeService(const std::filesystem::path::value_type* config) noexcept;
} // namespace ue::host
