#include "ToolNativeAdmission.hpp"

#include "NativeSha256.hpp"
#include "WorkspaceToolAccess.hpp"

#if defined(_WIN32)
#include "WindowsToolEvidence.hpp"
#elif defined(__linux__)
#include "LinuxToolEvidence.hpp"
#endif

namespace ue::development::detail
{
    namespace
    {
        struct SAdmissionContext
        {
            const Workspace& Owner;
            SNativeToolPolicy Host;
        };

        bool Trust(void* raw, const SToolRequest& request, EToolAdmissionPhase phase) noexcept
        {
            const auto& context = *static_cast<const SAdmissionContext*>(raw);
            return context.Host.Trust &&
                   context.Host.Trust(context.Host.Context, request, phase);
        }

        bool Environment(void* raw, const SToolRequest& request, EToolAdmissionPhase phase) noexcept
        {
            const auto& context = *static_cast<const SAdmissionContext*>(raw);
            return context.Host.Environment &&
                   context.Host.Environment(context.Host.Context, request, phase);
        }

        bool VerifyWorkspace(void* raw, const SToolRequest& request, EToolAdmissionPhase) noexcept
        {
            const auto& context = *static_cast<const SAdmissionContext*>(raw);
            return WorkspaceToolAccess::Verify(context.Owner, request.WorkspaceIncarnation,
                                               request.WorkingDirectory).has_value();
        }

        bool Authorize(void* raw, const SToolRequest& request, EToolAdmissionPhase phase) noexcept
        {
            const auto& context = *static_cast<const SAdmissionContext*>(raw);
            return context.Host.Authorize &&
                   context.Host.Authorize(context.Host.Context, request, phase);
        }

        TResult<SExecutableEvidence> Inspect(void*, const SToolRequest& request) noexcept
        {
            try
            {
#if defined(_WIN32)
                return InspectWindowsExecutable<product_detail::NativeSha256Hasher>(request);
#elif defined(__linux__)
                return InspectLinuxExecutable<product_detail::NativeSha256Hasher>(request);
#else
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
#endif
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

        SToolAdmissionPolicy Bind(SAdmissionContext& context) noexcept
        {
            return {&context, Trust, Environment, VerifyWorkspace, Authorize, Inspect};
        }
    } // namespace

    TResult<PreparedToolRequest> PrepareNativeTool(SToolRequest request, const Workspace& workspace,
                                                  SNativeToolPolicy policy) noexcept
    {
        SAdmissionContext context{workspace, policy};
        return PreparedToolRequest::Prepare(std::move(request), Bind(context));
    }

    TResult<std::unique_ptr<const SToolRequest>>
    ConsumeNativeTool(PreparedToolRequest prepared, const Workspace& workspace,
                      SNativeToolPolicy policy) noexcept
    {
        SAdmissionContext context{workspace, policy};
        return prepared.ConsumeForLaunch(Bind(context));
    }
} // namespace ue::development::detail
