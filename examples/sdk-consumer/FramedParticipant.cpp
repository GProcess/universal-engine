#include "FramedFixture.hpp"

#include <algorithm>

namespace ue::examples::framed
{
    TResult<void> Participant(information::ValueView state, contract::ArgumentSequenceView inputs,
                              invocation::InvocationOutputWriter& writer)
    {
        const auto* data = state.TryGet<SParticipantState>();
        const auto* input = inputs.size() == 1 ? inputs.front().Value.NativeView().TryGet<Bytes>()
                                               : nullptr;
        if (data == nullptr || input == nullptr)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        ++data->Calls;
        if (data->Catalog && data->Point)
        {
            const auto nested = data->Catalog->ResolveAutomatic(*data->Point);
            data->ReentryRefused = !nested && nested.error() == std::errc::device_or_resource_busy;
        }
        if (data->Fail)
            return std::unexpected(std::make_error_code(std::errc::io_error));
        auto bytes = *input;
        if (data->Reverse)
            std::ranges::reverse(bytes);
        auto owned = information::SemanticValue::Bind(
            *data->Representation, information::Value::Make<Bytes>(std::move(bytes)));
        if (!owned)
            return std::unexpected(owned.error());
        return writer.Add("output", std::move(*owned));
    }
} // namespace ue::examples::framed
