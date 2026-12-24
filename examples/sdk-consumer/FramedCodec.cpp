#include "FramedCodec.hpp"

#include <stdexcept>

namespace ue::examples::framed
{
    TResult<void> Codec(information::ValueView state, contract::ArgumentSequenceView inputs,
                        invocation::InvocationOutputWriter& writer)
    {
        namespace ext = ue::extension;
        const auto* data = state.TryGet<SCodecState>();
        const auto* request = inputs.size() == 1
                                  ? inputs.front().Value.NativeView().TryGet<ext::SFrameRequest>()
                                  : nullptr;
        if (data == nullptr || request == nullptr)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        ++data->Calls;
        if (data->Mode == ECodecMode::Throw)
            throw std::runtime_error("codec exception");
        ext::InteractionBytes bytes;
        if (request->Operation == ext::EFrameOperation::Encode)
        {
            if (request->Bytes.size() > ext::MaxInteractionPayload)
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            bytes.resize(ext::InteractionHeaderBytes + request->Bytes.size());
            bytes[0] = std::byte{1};
            bytes[1] = static_cast<std::byte>(request->Direction);
            for (std::size_t i = 0; i < 8; ++i)
                bytes[2 + i] = static_cast<std::byte>((request->Correlation >> (8 * i)) & 255U);
            for (std::size_t i = 0; i < 4; ++i)
                bytes[10 + i] = static_cast<std::byte>((request->Bytes.size() >> (8 * i)) & 255U);
            for (std::size_t i = 0; i < request->Bytes.size(); ++i)
                bytes[ext::InteractionHeaderBytes + i] = request->Bytes[i] ^ std::byte{0x5a};
            if (data->Mode == ECodecMode::WrongCorrelation)
                bytes[2] ^= std::byte{1};
            if (data->Mode == ECodecMode::WrongDirection)
                bytes[1] ^= std::byte{1};
            if (data->Mode == ECodecMode::WrongLength)
                bytes[10] ^= std::byte{1};
            if (data->Mode == ECodecMode::Truncated)
                bytes.pop_back();
            if (data->Mode == ECodecMode::Oversized)
                bytes.resize(ext::MaxInteractionPayload + ext::InteractionHeaderBytes + 1);
        }
        else
        {
            if (request->Bytes.size() < ext::InteractionHeaderBytes)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const auto encoded = request->Bytes.subspan(ext::InteractionHeaderBytes);
            bytes.resize(encoded.size());
            for (std::size_t i = 0; i < encoded.size(); ++i)
                bytes[i] = encoded[i] ^ std::byte{0x5a};
            if (data->Mode == ECodecMode::CorruptDecode && !bytes.empty())
                bytes.front() ^= std::byte{1};
        }
        auto owned = information::SemanticValue::Bind(
            *data->Representation,
            information::Value::Make<ext::InteractionBytes>(std::move(bytes)));
        if (!owned)
            return std::unexpected(owned.error());
        return writer.Add("bytes", std::move(*owned));
    }
} // namespace ue::examples::framed
