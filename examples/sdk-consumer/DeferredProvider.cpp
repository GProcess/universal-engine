#include "DeferredProvider.hpp"

#include <stdexcept>

namespace ue::examples::deferred
{
    TResult<void> SubmitDeferred(information::ValueView state,
                                 contract::ArgumentSequenceView inputs,
                                 invocation::InvocationOutputWriter&)
    {
        const auto* provider = state.TryGet<SProviderState>();
        const auto* submission =
            inputs.size() == 1
                ? inputs.front().Value.NativeView().TryGet<extension::DeferredSubmission>()
                : nullptr;
        if (provider == nullptr || submission == nullptr)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        // Fixture state is stable and owned by the synchronous caller.
        const auto& current = *provider;
        ++current.Calls;
        if (current.Mode == EProviderMode::NoLaunch)
            return {};
        const auto launched = submission->Launch();
        if (!launched)
            return launched;
        if (current.Mode == EProviderMode::Duplicate)
            (void)submission->Launch();
        if (current.Mode == EProviderMode::RefuseAfterLaunch)
            return std::unexpected(std::make_error_code(std::errc::io_error));
        if (current.Mode == EProviderMode::ThrowAfterLaunch)
            throw std::runtime_error("provider exception");
        if (current.Mode == EProviderMode::StopAfterLaunch && current.Stop)
            current.Stop->request_stop();
        return {};
    }
} // namespace ue::examples::deferred
