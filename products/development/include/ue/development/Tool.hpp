#pragma once

#include <ue/development/ToolRequest.hpp>
#include <ue/development/ToolResult.hpp>
#include <ue/development/Workspace.hpp>

namespace ue::development
{
    // Linux-only host provisioning. Native handles stay private. The host
    // must independently establish exclusive leaf ownership and prevent
    // migration, external entrants and tool mutation of controller state.
    // An attestation alone is not proof of those platform guarantees.
    struct SLinuxToolProvision
    {
        std::filesystem::path Path;
        std::array<std::uint64_t, 2> Identity{};
        void* Context = nullptr;
        bool (*Attest)(void*, const std::array<std::uint64_t, 2>&) noexcept = nullptr;
    };

    enum class EToolWaitOutcome
    {
        Ready,
        WaitTimeout,
        CleanupExpired
    };

    // Progress is redacted: no executable, argv, environment or raw output.
    struct SToolProgress
    {
        bool MayHaveRun = false;
        bool RootExited = false;
        bool TreeEmpty = false;
        bool ReadyToCollect = false;
        bool CleanupExpired = false;
        EToolStopCause StopCause = EToolStopCause::None;
        std::error_code LaunchError;
        std::error_code StopError;
        std::error_code ObservationError;
    };

    class ToolRecovery;

    class PreparedTool final
    {
    public:
        PreparedTool(const PreparedTool&) = delete;
        PreparedTool& operator=(const PreparedTool&) = delete;
        PreparedTool(PreparedTool&&) noexcept;
        PreparedTool& operator=(PreparedTool&&) noexcept;
        ~PreparedTool();

        [[nodiscard]] static TResult<PreparedTool>
        Prepare(SToolRequest request, const Workspace& workspace, SToolPolicy policy) noexcept;
        [[nodiscard]] bool HasValue() const noexcept;

    private:
        friend class ToolRecovery;
        struct SState;
        explicit PreparedTool(std::unique_ptr<SState> state) noexcept;
        std::unique_ptr<SState> State_;
    };

    // Exclusive lease on a host-owned native operation. Destruction of an
    // unfinished lease requests stop and returns it to its recovery owner.
    // All operations on a recovery owner and its leases are externally serialized.
    class ToolOperation final
    {
    public:
        ToolOperation(const ToolOperation&) = delete;
        ToolOperation& operator=(const ToolOperation&) = delete;
        ToolOperation(ToolOperation&&) noexcept;
        ToolOperation& operator=(ToolOperation&&) = delete;
        ~ToolOperation();

        [[nodiscard]] bool HasValue() const noexcept;
        [[nodiscard]] TResult<SToolProgress> Snapshot() const noexcept;
        [[nodiscard]] TResult<SToolProgress> Poll() noexcept;
        [[nodiscard]] TResult<EToolWaitOutcome> WaitUntil(execution::Deadline deadline) noexcept;
        [[nodiscard]] TResult<void> RequestStop() noexcept;
        [[nodiscard]] TResult<SToolResult> Collect() noexcept;

    private:
        friend class ToolRecovery;
        struct SState;
        explicit ToolOperation(std::unique_ptr<SState> state) noexcept;
        std::unique_ptr<SState> State_;
    };

    // One stable host-owned recovery slot. The host must service the live
    // operation and settle all recovery before destruction. Violating the
    // owner lifetime is fatal, not an autonomous crash cleanup mechanism.
    // Deadlines are observed during servicing; no hard native I/O bound.
    class ToolRecovery final
    {
    public:
        ToolRecovery() noexcept;
        ToolRecovery(const ToolRecovery&) = delete;
        ToolRecovery& operator=(const ToolRecovery&) = delete;
        ToolRecovery(ToolRecovery&&) = delete;
        ToolRecovery& operator=(ToolRecovery&&) = delete;
        ~ToolRecovery();

        // Consumes the preparation on every outcome. Linux requires explicit
        // provision; Windows requires nullptr. A postcreation failure is
        // returned as an operation carrying the cleanup obligation.
        [[nodiscard]] TResult<ToolOperation>
        Start(PreparedTool prepared, const Workspace& workspace, SToolPolicy policy,
              const SLinuxToolProvision* provision = nullptr) noexcept;
        [[nodiscard]] bool Occupied() const noexcept;
        [[nodiscard]] bool HasPendingRecovery() const noexcept;
        [[nodiscard]] TResult<ToolOperation> Recover() noexcept;

    private:
        struct SState;
        std::unique_ptr<SState> State_;
    };
} // namespace ue::development
