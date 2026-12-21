#include <ue/abi/Compatibility.hpp>

namespace ue::benchmarks
{
    // Independent manual equivalent for a single known preference (ABI 1.0).
    abi::AbiNegotiationResult
    ReferenceNegotiate(ue_abi_extension_query_fn query,
                       std::span<const abi::SAbiVersion> preferences) noexcept
    {
        using namespace abi;
        using enum EAbiFailurePhase;
        using enum EAbiFailureReason;

        if (!query)
        {
            return std::unexpected(SAbiFailure{Selection, MissingQuery, {}, {}, 0});
        }
        for (const auto version : preferences)
        {
            if (version.Major != 1 || version.Minor != 0)
            {
                continue;
            }
            ue_abi_extension_descriptor descriptor{};
            const auto status = query(1, 0, 12, &descriptor);
            if (status == 0)
            {
                if (descriptor.struct_size != 12)
                {
                    return std::unexpected(
                        SAbiFailure{Validation, InvalidSize, version, status, 1});
                }
                if (descriptor.abi_major != 1 || descriptor.abi_minor != 0)
                {
                    return std::unexpected(
                        SAbiFailure{Validation, VersionMismatch, version, status, 1});
                }
                return SAbiNegotiation{descriptor, 1};
            }
            if (descriptor.struct_size || descriptor.abi_major || descriptor.abi_minor)
            {
                return std::unexpected(
                    SAbiFailure{Validation, ModifiedFailureOutput, version, status, 1});
            }
            const auto reason = status == 2   ? IncompatibleVersion
                                : status <= 5 ? ProducerFailure
                                              : UnknownStatus;
            return std::unexpected(SAbiFailure{Query, reason, version, status, 1});
        }
        return std::unexpected(SAbiFailure{Selection, NoKnownVersion, {}, {}, 0});
    }

    ue_abi_status UE_ABI_CALL RefuseAbi(std::uint32_t, std::uint32_t, std::uint32_t,
                                        ue_abi_extension_descriptor*) noexcept
    {
        return UE_ABI_INCOMPATIBLE_VERSION;
    }

    ue_abi_status UE_ABI_CALL MalformAbi(std::uint32_t, std::uint32_t, std::uint32_t,
                                         ue_abi_extension_descriptor* output) noexcept
    {
        *output = {13, 1, 0};
        return UE_ABI_OK;
    }
} // namespace ue::benchmarks
