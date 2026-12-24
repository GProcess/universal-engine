#include "EnvelopeLoader.hpp"

#include <algorithm>
#include <array>

namespace ue::examples::loading
{
    TResult<void> DecodeEnvelope(information::ValueView state,
                                 contract::ArgumentSequenceView inputs,
                                 invocation::InvocationOutputWriter& writer)
    {
        const auto* context = state.TryGet<SEnvelopeState>();
        if (context == nullptr || context->Artifact == nullptr || context->Calls == nullptr)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        ++*context->Calls;
        const auto* package = inputs.size() == 1 ?
            inputs.front().Value.NativeView().TryGet<extension::LoaderBytes>() : nullptr;
        constexpr std::array<unsigned char, 5> magic{'U', 'E', 'P', 'K', 1};
        constexpr std::size_t header = magic.size() + 4;
        if (package == nullptr || package->size() < header ||
            package->size() > extension::MaxLoaderPackageBytes ||
            !std::equal(magic.begin(), magic.end(), package->begin()))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        std::uint32_t count = 0;
        for (std::size_t i = 0; i < 4; ++i)
            count |= static_cast<std::uint32_t>((*package)[magic.size() + i]) << (8 * i);
        if (count == 0 || count > extension::MaxNativeArtifactBytes ||
            count != package->size() - header)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));

        auto owned = information::SemanticValue::Bind(
            *context->Artifact,
            information::Value::Make<extension::LoaderBytes>(package->begin() + header,
                                                              package->end()));
        if (!owned)
            return std::unexpected(owned.error());
        return writer.Add("artifact", std::move(*owned));
    }
} // namespace ue::examples::loading
