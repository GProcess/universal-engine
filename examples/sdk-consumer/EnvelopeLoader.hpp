#pragma once

#include <ue/extension/ExtensionLoading.hpp>

namespace ue::examples::loading
{
    // Independent trusted static extension, implementing an illustrative
    // versioned envelope. The host neither interprets the envelope nor
    // accepts a native handle from the provider.
    struct SEnvelopeState
    {
        const information::NativeRepresentation* Artifact;
        unsigned int* Calls;
    };

    TResult<void> DecodeEnvelope(information::ValueView state,
                                 contract::ArgumentSequenceView inputs,
                                 invocation::InvocationOutputWriter& writer);
} // namespace ue::examples::loading
