#include <ue/development/Tool.hpp>

#include "ToolCollection.hpp"
#include "ToolNativeAdmission.hpp"

#if defined(_WIN32)
#include "WindowsToolOperation.hpp"
#elif defined(__linux__)
#include "LinuxToolOperation.hpp"
#else
#error Unsupported Development tool supervisor
#endif

namespace ue::development
{
    namespace
    {
#if defined(_WIN32)
        using NativeRecovery = detail::WindowsToolRecovery;
#else
        using NativeRecovery = detail::LinuxToolRecovery;
#endif
        std::error_code Invalid() noexcept
        {
            return std::make_error_code(std::errc::invalid_argument);
        }
        std::error_code NoMemory() noexcept
        {
            return std::make_error_code(std::errc::not_enough_memory);
        }
    } // namespace

    struct PreparedTool::SState
    {
        explicit SState(detail::PreparedToolRequest prepared) noexcept
            : Prepared(std::move(prepared))
        {
        }
        detail::PreparedToolRequest Prepared;
    };

    struct ToolOperation::SState
    {
        std::optional<NativeRecovery::Lease> Lease;
    };

    struct ToolRecovery::SState
    {
        NativeRecovery Native;
    };

    PreparedTool::PreparedTool(std::unique_ptr<SState> state) noexcept : State_(std::move(state)) {}
    PreparedTool::PreparedTool(PreparedTool&&) noexcept = default;
    PreparedTool& PreparedTool::operator=(PreparedTool&&) noexcept = default;
    PreparedTool::~PreparedTool() = default;

    TResult<PreparedTool> PreparedTool::Prepare(SToolRequest request, const Workspace& workspace,
                                                 SToolPolicy policy) noexcept
    {
        auto prepared = detail::PrepareNativeTool(std::move(request), workspace, policy);
        if (!prepared)
            return std::unexpected(prepared.error());
        try
        {
            return PreparedTool{std::make_unique<SState>(std::move(*prepared))};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(NoMemory());
        }
    }

    bool PreparedTool::HasValue() const noexcept
    {
        return State_ && State_->Prepared.HasValue();
    }

    ToolOperation::ToolOperation(std::unique_ptr<SState> state) noexcept : State_(std::move(state)) {}
    ToolOperation::ToolOperation(ToolOperation&&) noexcept = default;
    ToolOperation::~ToolOperation() = default;

    bool ToolOperation::HasValue() const noexcept
    {
        return State_ && State_->Lease && State_->Lease->Get();
    }

    TResult<SToolProgress> ToolOperation::Snapshot() const noexcept
    {
        if (!HasValue())
            return std::unexpected(Invalid());
        const auto& state = *State_->Lease->Get();
        return SToolProgress{state.MayHaveRun(), state.RootExited(), state.TreeEmpty(),
                             state.CanRelease(), state.CleanupExpired(), state.StopCause(),
                             state.LaunchError(), state.StopError(), state.ObservationError()};
    }

    TResult<SToolProgress> ToolOperation::Poll() noexcept
    {
        if (!HasValue())
            return std::unexpected(Invalid());
        State_->Lease->Get()->Poll();
        return Snapshot();
    }

    TResult<EToolWaitOutcome> ToolOperation::WaitUntil(execution::Deadline deadline) noexcept
    {
        if (!HasValue())
            return std::unexpected(Invalid());
        auto& state = *State_->Lease->Get();
        const auto waited = state.WaitUntil(deadline);
        if (!waited)
            return std::unexpected(waited.error());
        if (*waited)
            return EToolWaitOutcome::Ready;
        return state.CleanupExpired() ? EToolWaitOutcome::CleanupExpired
                                      : EToolWaitOutcome::WaitTimeout;
    }

    TResult<void> ToolOperation::RequestStop() noexcept
    {
        if (!HasValue())
            return std::unexpected(Invalid());
        State_->Lease->Get()->RequestStop();
        // Request acceptance is not evidence that native termination worked.
        return {};
    }

    TResult<SToolResult> ToolOperation::Collect() noexcept
    {
        if (!HasValue())
            return std::unexpected(Invalid());
        auto result = detail::CollectToolResult(*State_->Lease);
        if (result)
            State_.reset();
        return result;
    }

    ToolRecovery::ToolRecovery() noexcept = default;
    ToolRecovery::~ToolRecovery() = default;

    bool ToolRecovery::Occupied() const noexcept
    {
        return State_ && State_->Native.Occupied();
    }

    bool ToolRecovery::HasPendingRecovery() const noexcept
    {
        return State_ && State_->Native.HasPendingRecovery();
    }

    TResult<ToolOperation> ToolRecovery::Start(PreparedTool prepared, const Workspace& workspace,
                                                SToolPolicy policy,
                                                const SLinuxToolProvision* provision) noexcept
    {
        if (!prepared.HasValue())
            return std::unexpected(Invalid());
        if (Occupied())
            return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
#if defined(_WIN32)
        if (provision)
            return std::unexpected(Invalid());
#else
        if (!provision || !provision->Attest)
            return std::unexpected(Invalid());
#endif
        try
        {
            // Every facade allocation happens before native process creation.
            if (!State_)
                State_ = std::make_unique<SState>();
            auto operation = std::make_unique<ToolOperation::SState>();
#if defined(_WIN32)
            auto lease = detail::StartWindowsTool(std::move(prepared.State_->Prepared), workspace,
                                                   policy, State_->Native);
#else
            const detail::SLinuxCgroupProvision native{provision->Path, provision->Identity,
                                                       {provision->Context, provision->Attest}};
            auto lease = detail::StartLinuxTool(std::move(prepared.State_->Prepared), workspace,
                                                 policy, native, State_->Native);
#endif
            if (!lease)
                return std::unexpected(lease.error());
            operation->Lease.emplace(std::move(*lease));
            return ToolOperation{std::move(operation)};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(NoMemory());
        }
        catch (const std::system_error& error)
        {
            return std::unexpected(error.code());
        }
        catch (const std::length_error&)
        {
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }
    }

    TResult<ToolOperation> ToolRecovery::Recover() noexcept
    {
        if (!HasPendingRecovery())
            return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
        try
        {
            auto operation = std::make_unique<ToolOperation::SState>();
            auto lease = State_->Native.Recover();
            if (!lease)
                return std::unexpected(lease.error());
            operation->Lease.emplace(std::move(*lease));
            return ToolOperation{std::move(operation)};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(NoMemory());
        }
    }
} // namespace ue::development
