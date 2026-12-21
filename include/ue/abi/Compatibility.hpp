#pragma once

#include <ue/abi/Extension.h>

#include <cstdint>
#include <expected>
#include <optional>
#include <span>

namespace ue::abi
{
    struct SAbiVersion
    {
        std::uint32_t Major;
        std::uint32_t Minor;

        [[nodiscard]] constexpr bool operator==(const SAbiVersion&) const noexcept = default;
    };

    inline constexpr SAbiVersion AbiV1{UE_ABI_MAJOR, UE_ABI_MINOR};

    enum class EAbiFailurePhase
    {
        Selection,
        Query,
        Validation
    };

    enum class EAbiFailureReason
    {
        MissingQuery,
        NoKnownVersion,
        IncompatibleVersion,
        ProducerFailure,
        UnknownStatus,
        ModifiedFailureOutput,
        InsufficientCapacity,
        InvalidSize,
        VersionMismatch
    };

    struct SAbiFailure
    {
        EAbiFailurePhase Phase;
        EAbiFailureReason Reason;
        std::optional<SAbiVersion> Requested;
        std::optional<ue_abi_status> Status;
        std::uint32_t Attempts;
    };

    struct SAbiNegotiation
    {
        ue_abi_extension_descriptor Descriptor;
        std::uint32_t Attempts;
    };

    using AbiNegotiationResult = std::expected<SAbiNegotiation, SAbiFailure>;

    [[nodiscard]] constexpr bool IsKnownAbiVersion(SAbiVersion version) noexcept
    {
        return version == AbiV1;
    }

    // The descriptor reference must designate a live, readable object.
    // Capacity is the established available byte count, not a pointer probe.
    [[nodiscard]] constexpr std::expected<void, EAbiFailureReason>
    ValidateAbiDescriptor(SAbiVersion requested, std::uint32_t capacity,
                          const ue_abi_extension_descriptor& descriptor) noexcept
    {
        if (!IsKnownAbiVersion(requested))
        {
            return std::unexpected(EAbiFailureReason::NoKnownVersion);
        }
        if (capacity < UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE)
        {
            return std::unexpected(EAbiFailureReason::InsufficientCapacity);
        }
        if (descriptor.struct_size != UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE)
        {
            return std::unexpected(EAbiFailureReason::InvalidSize);
        }
        if (descriptor.abi_major != requested.Major || descriptor.abi_minor != requested.Minor)
        {
            return std::unexpected(EAbiFailureReason::VersionMismatch);
        }
        return {};
    }

    // Only already trusted, live native entry points are admissible.
    // The caller owns the preference sequence and keeps the code live through this call.
    // Unknown versions are skipped. Duplicate known preferences are attempted once.
    // ABI 1.0 is the sole implemented contract; no future layouts are inferred.
    [[nodiscard]] inline AbiNegotiationResult
    NegotiateAbi(ue_abi_extension_query_fn query,
                 std::span<const SAbiVersion> preferences) noexcept
    {
        using enum EAbiFailurePhase;
        using enum EAbiFailureReason;

        if (query == nullptr)
        {
            return std::unexpected(SAbiFailure{Selection, MissingQuery, {}, {}, 0});
        }

        // There is exactly one implemented contract, hence at most one call.
        for (const auto version : preferences)
        {
            if (!IsKnownAbiVersion(version))
            {
                continue;
            }

            ue_abi_extension_descriptor output{};
            const auto status = query(version.Major, version.Minor,
                                      UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE, &output);

            if (status != UE_ABI_OK)
            {
                if (output.struct_size != 0 || output.abi_major != 0 || output.abi_minor != 0)
                {
                    return std::unexpected(
                        SAbiFailure{Validation, ModifiedFailureOutput, version, status, 1});
                }

                // Once more contracts exist, only an explicit compatibility refusal
                // permits continuing to another distinct, known preference.
                const auto reason =
                    status == UE_ABI_INCOMPATIBLE_VERSION ? IncompatibleVersion
                    : status <= UE_ABI_INTERNAL_ERROR     ? ProducerFailure
                                                          : UnknownStatus;
                return std::unexpected(SAbiFailure{Query, reason, version, status, 1});
            }

            const auto checked =
                ValidateAbiDescriptor(version, UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE, output);
            if (!checked)
            {
                return std::unexpected(SAbiFailure{Validation, checked.error(), version, status, 1});
            }

            return SAbiNegotiation{output, 1};
        }

        return std::unexpected(SAbiFailure{Selection, NoKnownVersion, {}, {}, 0});
    }
} // namespace ue::abi
