#include "../app/host/Commands.hpp"
#include "../app/host/CompositionPlan.hpp"
#include "../app/integrations/CapacityApproval.hpp"
#include "../app/integrations/CapacityContracts.hpp"
#include "../app/integrations/CapacityReceipt.hpp"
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

    void CheckApproval()
    {
        using namespace host::capacity;
        const std::string revision(40, '1');
        const std::string image(64, 'a');
        const std::string native(64, 'b');
        const std::string external(64, 'c');
        const SDeploymentIdentity identity{revision, image, native, external, "1001"};
        const auto prefix = "schema=2\nrevision=" + revision + "\nhost_sha256=" + image +
                            "\nnative_sha256=" + native + "\nexternal_sha256=" + external +
                            "\noperator=1001\napproval=";
        const auto text = prefix + "review-1\nreceipt=off\n";
        const auto off = ReadApproval(text, identity);
        const auto on = ReadApproval(prefix + "review-1\nreceipt=on\n", identity);
        Check(off && !off->Receipt && on && on->Receipt);
        for (const auto suffix : {"\nreceipt=on\n", "a\n", "a\nreceipt=on", "a\nreceipt=yes\n",
                                  "a\nreceipt=off\nreceipt=on\n", "a b\nreceipt=on\n"})
            Check(!ReadApproval(prefix + suffix, identity));
        Check(!ReadApproval(text + '\0', identity));
        Check(!ReadApproval(prefix + std::string(65, 'x') + "\nreceipt=on\n", identity));
        Check(!ReadApproval(std::string(MaxApprovalBytes + 1, 'x'), identity));
        for (const auto field : {"schema=", "revision=", "host_sha256=", "native_sha256=",
                                 "external_sha256=", "operator="})
        {
            auto altered = text;
            altered.at(text.find(field) + std::string_view{field}.size()) = '0';
            Check(!ReadApproval(altered, identity));
        }
    }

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
        const host::SOffer& Record;
        const std::filesystem::path Receipt;
        bool ApproveReceipt = false;
    };

    bool AllowCall(const host::SOffer& offer, std::uint64_t, void* context) noexcept
    {
        const auto* admitted = static_cast<const SAdmission*>(context);
        return admitted && (&offer == &admitted->Native || &offer == &admitted->External ||
                            &offer == &admitted->Record);
    }

    bool AllowPlan(const host::SCompositionPlan& plan, std::uint64_t, void*) noexcept
    {
        return (plan.Id.Text() == "ue.capacity.plan" ||
                plan.Id.Text() == "ue.capacity.receipt_plan") &&
               plan.Definitions.size() == 1;
    }

    bool AllowNode(const host::SCompositionPlan& plan, std::size_t definition, std::size_t node,
                   const host::SOffer& offer, std::uint64_t input, void* context) noexcept
    {
        const auto* admitted = static_cast<const SAdmission*>(context);
        if (!admitted || definition != 0 || !AllowPlan(plan, input, context))
            return false;
        return (node == 0 && &offer == &admitted->Native) ||
               (node == 1 && &offer == &admitted->External) ||
               (node == 2 && plan.Id.Text() == "ue.capacity.receipt_plan" &&
                &offer == &admitted->Record);
    }

    std::optional<host::SApprovedEffect> Approve(const host::SOffer& offer,
                                                 const authority::ProtectedOperation& operation,
                                                 const contract::ContractProperty& requirement,
                                                 void* context) noexcept
    {
        const auto* admitted = static_cast<const SAdmission*>(context);
        if (!admitted || !admitted->ApproveReceipt || &offer != &admitted->Record ||
            operation.Declarations() != offer.Contract.Declarations() || !operation.Effect() ||
            operation.Effect()->Id().Text() != "ue.capacity.write_receipt" ||
            requirement.Id().Text() != "ue.capacity.receipt_authority" ||
            !operation.CheckRequirement(requirement))
            return {};
        return host::SApprovedEffect{std::cref(operation), std::cref(requirement),
                                     host::Clock::now() + std::chrono::seconds{15}};
    }

    TResult<void> Perform(const host::SOffer& offer, std::uint64_t input, std::uint64_t& output,
                          void* context)
    {
        const auto* admitted = static_cast<const SAdmission*>(context);
        if (!admitted || !admitted->ApproveReceipt || &offer != &admitted->Record)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        if (const auto written = host::capacity::WriteReceipt(admitted->Receipt, input); !written)
            return written;
        output = input;
        return {};
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Check(argc >= 7);
    CheckApproval();
    const auto nativePath = std::filesystem::absolute(std::filesystem::path{argv[1]});
    const auto digest = std::filesystem::path{argv[2]}.string();
    const auto externalPath = std::filesystem::absolute(std::filesystem::path{argv[3]});
    const auto receipt = std::filesystem::absolute(std::filesystem::path{argv[4]});
    const auto mode = std::filesystem::path{argv[5]}.string();
    Check(mode == "allow" || mode == "deny" || mode == "effect-deny" || mode == "late_effect");
    // Only the isolated launcher supplies this preselected target in its
    // dedicated, trusted build directory. This is not a general path policy.
    Check(receipt.filename() == "capacity-receipt.txt" &&
          std::filesystem::is_directory(receipt.parent_path()) &&
          !std::filesystem::is_symlink(receipt.parent_path()));
    const host::capacity::Definitions definitions;
    const auto kind = Take(ContributionKindId::Parse("ue.capacity.operation"));
    const std::array nativeOffers{
        host::SOffer{Take(ContributionId::Parse("ue.capacity.block_count")),
                     {1, 0, 0},
                     kind,
                     definitions.Blocks}};
    const std::array externalOffers{
        host::SOffer{Take(ContributionId::Parse("ue.capacity.byte_capacity")),
                     {1, 0, 0},
                     kind,
                     definitions.Capacity},
        host::SOffer{Take(ContributionId::Parse("ue.capacity.record")),
                     {1, 0, 0},
                     kind,
                     definitions.Record}};
    constexpr std::array versions{abi::AbiV1};
    const auto metadata =
        Take(ExtensionMetadata::Create(2, "ue.capacity.native", {1, 0, 0}, versions, digest));
    std::array modules{
        host::SModule{metadata, nativePath, {&metadata, metadata.DeclaredSha256()}, nativeOffers}};
    auto spec = Specification(externalPath);
    if (mode == "late_effect")
        spec.Environment.push_back({"UE_CAPACITY_TEST_FAULT", mode});
    Gate gate{};
    gate.AllowEffect = mode == "allow" || mode == "late_effect";
    const std::array sources{
        host::SExternalSource{Take(ExtensionId::Parse("ue.capacity.external")),
                              spec,
                              externalOffers,
                              {AdmitProcess, AdmitProcess, AdmitProcess, &spec},
                              {AdmitTransfer, &spec},
                              {AdmitSession, &gate}}};
    SAdmission admission{nativeOffers.front(), externalOffers.front(), externalOffers.back(),
                         receipt, mode != "deny"};
    const host::SProfile profile{Take(ExtensionId::Parse("ue.capacity.test")),
                                 modules,
                                 definitions.Views,
                                 {Trust, &modules.front()},
                                 {Location, &modules.front()},
                                 {AdmitNative, &modules.front()},
                                 {AllowCall, Approve, Perform, &admission},
                                 {AllowPlan, AllowNode, &admission},
                                 sources};
    // Drop the fixture-only prefix. The ordinary parser receives no artifact
    // paths, trust evidence or authority configuration.
    const auto command = std::filesystem::path{argv[6]};
    const int result = host::RunHost(argc - 5, argv + 5, {&profile, 1});
    if (command == std::filesystem::path{"validate"} || command == std::filesystem::path{"list"})
        Check(gate.Child == 0);
    return result;
}
