#pragma once

#include <ue/extension/ExtensionAuthority.hpp>

namespace ue::examples::restrictive
{
    enum class EMode
    {
        Normal,
        Duplicate,
        Outside,
        Foreign,
        Expired,
        Oversized,
        Fail,
        Throw
    };

    struct SPolicyState
    {
        const information::NativeRepresentation* Representation;
        EMode Mode = EMode::Normal;
        mutable unsigned int Calls = 0;
    };

    TResult<void> Select(information::ValueView state, contract::ArgumentSequenceView inputs,
                         invocation::InvocationOutputWriter& writer);
} // namespace ue::examples::restrictive
