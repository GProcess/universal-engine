#pragma once

#include <ue/extension/ExtensionExecution.hpp>

namespace ue::examples::deferred
{
    enum class EProviderMode
    {
        Normal,
        NoLaunch,
        Duplicate,
        RefuseAfterLaunch,
        ThrowAfterLaunch,
        StopAfterLaunch
    };

    struct SProviderState
    {
        EProviderMode Mode = EProviderMode::Normal;
        mutable unsigned int Calls = 0;
        std::stop_source* Stop = nullptr;
    };

    // Separately compiled trusted static executor. It selects the deferred
    // submission mechanism, not the target or its authority.
    TResult<void> SubmitDeferred(information::ValueView state,
                                 contract::ArgumentSequenceView inputs,
                                 invocation::InvocationOutputWriter&);
} // namespace ue::examples::deferred
