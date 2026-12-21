#include <ue/abi/Compatibility.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <type_traits>

namespace
{
    using namespace ue::abi;
    using enum EAbiFailurePhase;
    using enum EAbiFailureReason;

    constexpr std::array Preferences{SAbiVersion{9, 0}, AbiV1, AbiV1, SAbiVersion{1, 1}};
    constexpr ue_abi_extension_descriptor Valid{12, 1, 0};
    static_assert(IsKnownAbiVersion(AbiV1));
    static_assert(!IsKnownAbiVersion({1, 1}));
    static_assert(ValidateAbiDescriptor(AbiV1, 12, Valid).has_value());
    static_assert(noexcept(NegotiateAbi(nullptr, {})));
    static_assert(std::is_trivially_copyable_v<SAbiNegotiation>);

    // Test-only state; the adapter itself has no global state.
    struct SProbe
    {
        ue_abi_status Status = UE_ABI_OK;
        ue_abi_extension_descriptor Output = Valid;
        bool Write = true;
        unsigned Calls = 0;
        bool ArgumentsValid = true;
    };
    SProbe Probe;

    ue_abi_status UE_ABI_CALL ProbeQuery(std::uint32_t major, std::uint32_t minor, std::uint32_t capacity,
                                   ue_abi_extension_descriptor* output) noexcept
    {
        ++Probe.Calls;
        Probe.ArgumentsValid = Probe.ArgumentsValid && major == 1 && minor == 0 &&
                               capacity == 12 && output != nullptr;
        if (Probe.Write && output != nullptr)
        {
            *output = Probe.Output;
        }
        return Probe.Status;
    }

    bool Failed(const AbiNegotiationResult& result, EAbiFailurePhase phase,
                EAbiFailureReason reason, std::optional<ue_abi_status> status,
                unsigned attempts) noexcept
    {
        return !result && result.error().Phase == phase && result.error().Reason == reason &&
               result.error().Status == status && result.error().Attempts == attempts &&
               result.error().Requested ==
                   (attempts == 0 ? std::optional<SAbiVersion>{} : std::optional<SAbiVersion>{AbiV1});
    }

    bool Run()
    {
        const auto actual = NegotiateAbi(&ue_extension_query, Preferences);
        if (!actual || actual->Attempts != 1 || actual->Descriptor.struct_size != 12 ||
            actual->Descriptor.abi_major != 1 || actual->Descriptor.abi_minor != 0)
        {
            return false;
        }

        Probe = {};
        constexpr std::array unknown{SAbiVersion{0, 0}, SAbiVersion{1, 1}, SAbiVersion{2, 0},
                                     SAbiVersion{std::numeric_limits<std::uint32_t>::max(), 0}};
        if (!Failed(NegotiateAbi(nullptr, Preferences), Selection, MissingQuery, {}, 0) ||
            !Failed(NegotiateAbi(&ProbeQuery, {}), Selection, NoKnownVersion, {}, 0) ||
            !Failed(NegotiateAbi(&ProbeQuery, unknown), Selection, NoKnownVersion, {}, 0) ||
            Probe.Calls != 0)
        {
            return false;
        }

        const auto success = NegotiateAbi(&ProbeQuery, Preferences);
        if (!success || Probe.Calls != 1 || !Probe.ArgumentsValid ||
            success->Descriptor.struct_size != 12)
        {
            return false;
        }

        for (const auto status : {UE_ABI_INCOMPATIBLE_VERSION, UE_ABI_INVALID_ARGUMENT,
                                  UE_ABI_INSUFFICIENT_CAPACITY, UE_ABI_RESOURCE_EXHAUSTED,
                                  UE_ABI_INTERNAL_ERROR, UINT32_C(6),
                                  std::numeric_limits<std::uint32_t>::max()})
        {
            Probe = {status, {}, false};
            const auto reason = status == UE_ABI_INCOMPATIBLE_VERSION ? IncompatibleVersion
                                : status <= UE_ABI_INTERNAL_ERROR    ? ProducerFailure
                                                                     : UnknownStatus;
            if (!Failed(NegotiateAbi(&ProbeQuery, Preferences), Query, reason, status, 1) ||
                Probe.Calls != 1 || !Probe.ArgumentsValid)
            {
                return false;
            }
        }

        for (const auto modified : {ue_abi_extension_descriptor{1, 0, 0},
                                    ue_abi_extension_descriptor{0, 1, 0},
                                    ue_abi_extension_descriptor{0, 0, 1}})
        {
            Probe = {UE_ABI_INCOMPATIBLE_VERSION, modified, true};
            if (!Failed(NegotiateAbi(&ProbeQuery, Preferences), Validation, ModifiedFailureOutput,
                        UE_ABI_INCOMPATIBLE_VERSION, 1) ||
                Probe.Calls != 1)
            {
                return false;
            }
        }

        for (const auto invalidSize : {UINT32_C(0), UINT32_C(11), UINT32_C(13),
                                       std::numeric_limits<std::uint32_t>::max()})
        {
            Probe = {UE_ABI_OK, {invalidSize, 1, 0}, true};
            if (!Failed(NegotiateAbi(&ProbeQuery, Preferences), Validation, InvalidSize, UE_ABI_OK, 1) ||
                Probe.Calls != 1)
            {
                return false;
            }
        }

        for (const auto invalid : {ue_abi_extension_descriptor{12, 2, 0},
                                   ue_abi_extension_descriptor{12, 1, 1}})
        {
            Probe = {UE_ABI_OK, invalid, true};
            if (!Failed(NegotiateAbi(&ProbeQuery, Preferences), Validation, VersionMismatch, UE_ABI_OK,
                        1) ||
                Probe.Calls != 1)
            {
                return false;
            }
        }

        Probe = {UE_ABI_OK, {}, false};
        if (!Failed(NegotiateAbi(&ProbeQuery, Preferences), Validation, InvalidSize, UE_ABI_OK, 1))
        {
            return false;
        }

        for (std::uint32_t capacity = 0; capacity < 12; ++capacity)
        {
            const auto result = ValidateAbiDescriptor(AbiV1, capacity, Valid);
            if (result || result.error() != InsufficientCapacity)
            {
                return false;
            }
        }

        const auto unknownContract = ValidateAbiDescriptor({1, 1}, 12, Valid);
        return !unknownContract && unknownContract.error() == NoKnownVersion &&
               ValidateAbiDescriptor(AbiV1, 12, Valid).has_value() &&
               ValidateAbiDescriptor(AbiV1, 16, Valid).has_value();
    }
} // namespace

int main()
{
    if (!Run())
    {
        std::cerr << "ABI compatibility and negotiation qualification failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "ABI compatibility and negotiation: OK\n";
    return EXIT_SUCCESS;
}
