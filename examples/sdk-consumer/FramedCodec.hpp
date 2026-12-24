#pragma once

#include <ue/extension/ExtensionInteraction.hpp>

namespace ue::examples::framed
{
    enum class ECodecMode
    {
        Normal,
        WrongCorrelation,
        WrongDirection,
        WrongLength,
        Truncated,
        Oversized,
        CorruptDecode,
        Throw
    };

    struct SCodecState
    {
        const information::NativeRepresentation* Representation;
        ECodecMode Mode = ECodecMode::Normal;
        mutable unsigned int Calls = 0;
    };

    TResult<void> Codec(information::ValueView state, contract::ArgumentSequenceView inputs,
                        invocation::InvocationOutputWriter& writer);
} // namespace ue::examples::framed
