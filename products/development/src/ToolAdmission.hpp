#pragma once

#include "ToolOutput.hpp"
#include "ToolRequestValidation.hpp"

#include <ue/execution/Temporal.hpp>
#include <ue/foundation/Result.hpp>

#include <array>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ue::development::detail
{
    struct SExecutableEvidence
    {
        std::array<std::uint64_t, 3> Identity{};
        std::array<std::byte, 32> Digest{};
        std::uint64_t Size = 0;
        bool operator==(const SExecutableEvidence&) const = default;
    };

    struct SToolDescriptor
    {
        std::string Id;
        std::filesystem::path Executable;
        std::string Version;
        std::string Provenance;
        SExecutableEvidence Expected;
        std::vector<std::string> Permissions;
    };

    struct SStreamLimits
    {
        std::size_t Retain = 0;
        std::size_t Observe = 0;
        [[nodiscard]] bool Valid() const noexcept
        {
            return Retain <= MaximumRetainedOutput && Retain <= Observe &&
                   Observe <= MaximumObservedOutput;
        }
    };

    struct SToolRequest
    {
        SToolDescriptor Tool;
        std::filesystem::path WorkingDirectory;
        std::vector<std::string> Arguments;
        std::vector<SToolEnvironmentEntry> Environment;
        std::uint64_t WorkspaceIncarnation = 0;
        std::string Effect;
        execution::Deadline Deadline{};
        execution::MonotonicDuration CleanupWait{};
        std::uint32_t ProcessLimit = 0;
        SStreamLimits Stdout;
        SStreamLimits Stderr;
    };

    enum class EToolAdmissionPhase
    {
        Preparation,
        Launch
    };

    // Internal wiring only. The supervisor must provide native inspection and
    // workspace verification, not accept an untrusted caller's observations.
    // Host callbacks are synchronous, non-reentrant and must preserve the
    // stable trusted namespace. Neither a digest nor a request grants authority.
    using ToolAdmissionCheck = bool (*)(void*, const SToolRequest&, EToolAdmissionPhase) noexcept;
    using ExecutableInspection =
        TResult<SExecutableEvidence> (*)(void*, const SToolRequest&) noexcept;

    struct SToolAdmissionPolicy
    {
        void* Context = nullptr;
        ToolAdmissionCheck Trust = nullptr;
        ToolAdmissionCheck Environment = nullptr;
        ToolAdmissionCheck Workspace = nullptr;
        ToolAdmissionCheck Authorize = nullptr;
        ExecutableInspection Inspect = nullptr;
    };

    [[nodiscard]] inline bool ValidToolId(std::string_view text) noexcept
    {
        if (text.size() > 127)
            return false;
        bool first = true;
        bool qualified = false;
        for (const char value : text)
        {
            const bool letter = value >= 'a' && value <= 'z';
            if (first)
            {
                if (!letter)
                    return false;
                first = false;
            }
            else if (value == '.')
            {
                qualified = true;
                first = true;
            }
            else if (!letter && !(value >= '0' && value <= '9') && value != '_')
                return false;
        }
        return qualified && !first;
    }

    [[nodiscard]] inline bool ValidToolMetadata(std::string_view text) noexcept
    {
        return !text.empty() && text.find('\0') == text.npos && product_detail::ValidUtf8(text);
    }

    [[nodiscard]] inline bool ValidToolRequest(const SToolRequest& request)
    {
        if (!ValidToolId(request.Tool.Id) || !ValidToolMetadata(request.Tool.Version) ||
            !ValidToolMetadata(request.Tool.Provenance) || !ValidToolMetadata(request.Effect) ||
            request.Tool.Expected.Size == 0 || request.WorkspaceIncarnation == 0 ||
            request.ProcessLimit == 0 || !request.Stdout.Valid() || !request.Stderr.Valid() ||
            request.Deadline == execution::Deadline::max() ||
            request.CleanupWait <= execution::MonotonicDuration::zero() ||
            !execution::MakeDeadline(execution::MonotonicClock::now(), request.CleanupWait))
            return false;
        for (const auto& permission : request.Tool.Permissions)
            if (!ValidToolMetadata(permission))
                return false;
        return ValidToolInvocationText(request.Tool.Executable, request.WorkingDirectory,
                                       request.Arguments, request.Environment);
    }

    [[nodiscard]] inline TResult<void> CheckToolAdmission(const SToolRequest& request,
                                                         SToolAdmissionPolicy policy,
                                                         EToolAdmissionPhase phase) noexcept
    {
        try
        {
            if (!ValidToolRequest(request))
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            if (execution::IsExpired(request.Deadline, execution::MonotonicClock::now()))
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            if (!policy.Trust || !policy.Environment || !policy.Workspace || !policy.Authorize ||
                !policy.Inspect || !policy.Trust(policy.Context, request, phase) ||
                !policy.Environment(policy.Context, request, phase) ||
                !policy.Workspace(policy.Context, request, phase) ||
                !policy.Authorize(policy.Context, request, phase))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            const auto observed = policy.Inspect(policy.Context, request);
            if (!observed)
                return std::unexpected(observed.error());
            if (*observed != request.Tool.Expected ||
                !policy.Trust(policy.Context, request, phase) ||
                !policy.Environment(policy.Context, request, phase) ||
                !policy.Workspace(policy.Context, request, phase) ||
                !policy.Authorize(policy.Context, request, phase))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            if (execution::IsExpired(request.Deadline, execution::MonotonicClock::now()))
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            return {};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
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

    // Internal preparation owns an immutable snapshot. The final gate consumes
    // it on every outcome. The native supervisor must invoke that gate after
    // its prelaunch resource preparation and directly before native creation.
    class PreparedToolRequest final
    {
    public:
        PreparedToolRequest(const PreparedToolRequest&) = delete;
        PreparedToolRequest& operator=(const PreparedToolRequest&) = delete;
        PreparedToolRequest(PreparedToolRequest&&) noexcept = default;
        PreparedToolRequest& operator=(PreparedToolRequest&&) noexcept = default;

        [[nodiscard]] static TResult<PreparedToolRequest>
        Prepare(SToolRequest request, SToolAdmissionPolicy policy) noexcept
        {
            try
            {
                auto owned = std::make_unique<const SToolRequest>(std::move(request));
                const auto admitted =
                    CheckToolAdmission(*owned, policy, EToolAdmissionPhase::Preparation);
                if (!admitted)
                    return std::unexpected(admitted.error());
                return PreparedToolRequest{std::move(owned)};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Request_ != nullptr;
        }

        // Borrow the immutable snapshot only to provision native resources.
        // No authority to create a process follows from this view.
        [[nodiscard]] const SToolRequest* View() const& noexcept
        {
            return Request_.get();
        }
        const SToolRequest* View() const&& = delete;

        [[nodiscard]] TResult<std::unique_ptr<const SToolRequest>>
        ConsumeForLaunch(SToolAdmissionPolicy policy) noexcept
        {
            auto owned = std::move(Request_);
            if (!owned)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const auto admitted = CheckToolAdmission(*owned, policy, EToolAdmissionPhase::Launch);
            if (!admitted)
                return std::unexpected(admitted.error());
            return owned;
        }

    private:
        explicit PreparedToolRequest(std::unique_ptr<const SToolRequest> request) noexcept
            : Request_(std::move(request))
        {
        }
        std::unique_ptr<const SToolRequest> Request_;
    };
} // namespace ue::development::detail
