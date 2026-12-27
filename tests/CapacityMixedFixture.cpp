#include "../app/host/Commands.hpp"
#include "../app/host/CompositionPlan.hpp"
#include "../app/integrations/CapacityContracts.hpp"
#include "CapacityTestSupport.hpp"

#include <array>
#include <filesystem>
#include <string_view>

namespace
{
    using namespace ue;
    using namespace ue::extension;
    using namespace ue::information;
    using namespace ue::host::capacity_test;
    namespace host = ue::host;

    // Separate noninstalled test deployment, not an operator trust interface.
    // The isolated launcher establishes the trusted build and import environment.
    bool AdmitNative(const ExtensionMetadata& metadata, void* context) noexcept
    {
        const auto* module = static_cast<const host::SModule*>(context);
        return module && module->Declaration.Matches(metadata);
    }

    ETrustDecision Trust(const ExtensionMetadata& metadata, const SHostEvidence& observed,
                         void* context) noexcept
    {
        return AdmitNative(metadata, context) && observed.ObservedMetadata &&
                       observed.ObservedMetadata->Matches(metadata) &&
                       observed.ObservedSha256 == metadata.DeclaredSha256()
                   ? ETrustDecision::Approved
                   : ETrustDecision::Denied;
    }

    bool Location(ENativeEnvironmentStage, const ExtensionMetadata& metadata,
                  const std::filesystem::path& path, void* context) noexcept
    {
        return AdmitNative(metadata, context) &&
               path == static_cast<const host::SModule*>(context)->Path;
    }

    struct SAdmission
    {
        const host::SOffer& Native;
        const host::SOffer& External;
    };

    bool AllowCall(const host::SOffer& offer, std::uint64_t, void* context) noexcept
    {
        const auto* admitted = static_cast<const SAdmission*>(context);
        return admitted && (&offer == &admitted->Native || &offer == &admitted->External);
    }

    bool AllowPlan(const host::SCompositionPlan& plan, std::uint64_t, void*) noexcept
    {
        return plan.Id.Text() == "ue.capacity.plan" && plan.Definitions.size() == 1;
    }

    bool AllowNode(const host::SCompositionPlan& plan, std::size_t definition, std::size_t node,
                   const host::SOffer& offer, std::uint64_t input, void* context) noexcept
    {
        return definition == 0 && node < 2 && AllowPlan(plan, input, context) &&
               AllowCall(offer, input, context);
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Check(argc >= 5);
    const auto nativePath = std::filesystem::absolute(std::filesystem::path{argv[1]});
    const auto digest = std::filesystem::path{argv[2]}.string();
    const auto externalPath = std::filesystem::absolute(std::filesystem::path{argv[3]});
    const host::capacity::Definitions definitions;
    const auto kind = Take(ContributionKindId::Parse("ue.capacity.operation"));
    const std::array nativeOffers{host::SOffer{
        Take(ContributionId::Parse("ue.capacity.block_count")), {1, 0, 0}, kind,
        definitions.Blocks}};
    const std::array externalOffers{host::SOffer{
        Take(ContributionId::Parse("ue.capacity.byte_capacity")), {1, 0, 0}, kind,
        definitions.Capacity}};
    constexpr std::array versions{abi::AbiV1};
    const auto metadata = Take(ExtensionMetadata::Create(
        2, "ue.capacity.native", {1, 0, 0}, versions, digest));
    std::array modules{host::SModule{metadata, nativePath,
                                    {&metadata, metadata.DeclaredSha256()}, nativeOffers}};
    auto spec = Specification(externalPath);
    Gate gate{};
    const std::array sources{host::SExternalSource{
        Take(ExtensionId::Parse("ue.capacity.external")), spec, externalOffers,
        {AdmitProcess, AdmitProcess, AdmitProcess, &spec}, {AdmitTransfer, &spec},
        {AdmitSession, &gate}}};
    SAdmission admission{nativeOffers.front(), externalOffers.front()};
    const host::SProfile profile{Take(ExtensionId::Parse("ue.capacity.test")),
                                 modules,
                                 definitions.Views,
                                 {Trust, &modules.front()},
                                 {Location, &modules.front()},
                                 {AdmitNative, &modules.front()},
                                 {AllowCall, nullptr, nullptr, &admission},
                                 {AllowPlan, AllowNode, &admission},
                                 sources};
    // Drop the fixture-only prefix. The ordinary parser receives no artifact
    // paths, trust evidence or authority configuration.
    const auto command = std::filesystem::path{argv[4]};
    const int result = host::RunHost(argc - 3, argv + 3, {&profile, 1});
    if (command == std::filesystem::path{"validate"} || command == std::filesystem::path{"list"})
        Check(gate.Child == 0);
    return result;
}
