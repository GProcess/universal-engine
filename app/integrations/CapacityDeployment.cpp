#include "../host/Commands.hpp"
#include "../host/CompositionPlan.hpp"
#include "CapacityApproval.hpp"
#include "CapacityContracts.hpp"
#include "CapacityReceipt.hpp"

#if defined(_WIN32)
#include "CapacityWindows.hpp"
#else
#include <openssl/evp.h>
#endif

#if defined(UE_CAPACITY_TEST_PINS)
#include "CapacityTestPins.hpp"
#endif

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#endif

namespace
{
    namespace host = ue::host;
    using namespace ue;
    using namespace ue::extension;
    using namespace ue::information;
    using namespace ue::process;

    constexpr std::string_view NativePin = UE_CAPACITY_NATIVE_SHA256;
    constexpr std::string_view ExternalPin = UE_CAPACITY_EXTERNAL_SHA256;
#if defined(_WIN32)
    using SPlatform = host::capacity::WindowsDeployment;
#else
#if !defined(UE_CAPACITY_PREBUILT)
    constexpr std::string_view Approval = UE_CAPACITY_APPROVAL;
    constexpr bool ReceiptEnabled = UE_CAPACITY_ALLOW_RECEIPT;
#else
    constexpr auto HostPath = "/var/lib/universal-engine-capacity/universal-engine-capacity-host";
#endif
    constexpr auto Root = "/var/lib/universal-engine-capacity";
    constexpr auto NativePath = "/var/lib/universal-engine-capacity/libue_capacity_native.so";
    constexpr auto ExternalPath = "/var/lib/universal-engine-capacity/ue_capacity_external";
    constexpr auto ManifestPath = "/var/lib/universal-engine-capacity/deployment.approval";
    constexpr auto ReceiptDirectory = "/var/lib/universal-engine-capacity/receipt";
    constexpr auto ReceiptPath = "/var/lib/universal-engine-capacity/receipt/capacity-receipt.txt";
    constexpr std::size_t MaximumArtifactBytes = 16 * 1024 * 1024;

    struct SFile
    {
        explicit SFile(int fd) noexcept : Fd(fd)
        {
        }
        ~SFile()
        {
            if (Fd >= 0)
                ::close(Fd);
        }
        SFile(const SFile&) = delete;
        SFile& operator=(const SFile&) = delete;
        int Fd;
    };

    bool RootDirectory(const char* path) noexcept
    {
        struct stat status{};
        return ::lstat(path, &status) == 0 && S_ISDIR(status.st_mode) && status.st_uid == 0 &&
               !(status.st_mode & (S_IWGRP | S_IWOTH));
    }

    bool TrustedEnvironment() noexcept
    {
        // This is a conservative runtime check, not a reconstruction of host
        // startup. The independent administrator approval must establish the
        // trusted launcher, local mounts, loader/import closure and no
        // privileged or concurrent replacement throughout the command.
        if (::getuid() == 0 || ::getuid() != ::geteuid() || ::getgid() != ::getegid() ||
            !RootDirectory("/") || !RootDirectory("/var") || !RootDirectory("/var/lib") ||
            !RootDirectory(Root) || !RootDirectory("/dev"))
            return false;
        for (auto entry = ::environ; entry && *entry; ++entry)
        {
            const std::string_view value{*entry};
            if (value.starts_with("LD_") || value.starts_with("GLIBC_TUNABLES=") ||
                value.starts_with("OPENSSL_"))
                return false;
        }
        struct stat nullDevice{};
        return ::lstat("/dev/null", &nullDevice) == 0 && S_ISCHR(nullDevice.st_mode) &&
               nullDevice.st_uid == 0 && major(nullDevice.st_rdev) == 1 &&
               minor(nullDevice.st_rdev) == 3;
    }

    bool ProtectedFile(const struct stat& status) noexcept
    {
        return S_ISREG(status.st_mode) && status.st_uid == 0 && status.st_nlink == 1 &&
               !(status.st_mode & (S_IWGRP | S_IWOTH | S_ISUID | S_ISGID)) && status.st_size > 0;
    }

    bool SameStamp(const struct stat& a, const struct stat& b) noexcept
    {
        return ProtectedFile(a) && ProtectedFile(b) && a.st_dev == b.st_dev &&
               a.st_ino == b.st_ino && a.st_mode == b.st_mode && a.st_size == b.st_size &&
               a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec &&
               a.st_ctim.tv_sec == b.st_ctim.tv_sec && a.st_ctim.tv_nsec == b.st_ctim.tv_nsec;
    }

    bool CurrentFile(const char* path, const struct stat& expected) noexcept
    {
        struct stat observed{};
        return ::lstat(path, &observed) == 0 && SameStamp(expected, observed);
    }

    bool ReadApprovedManifest(struct stat& stamp, bool& receipt)
    {
#if !defined(UE_CAPACITY_PREBUILT)
        if (Approval.empty() || !IsSha256Hex(NativePin) || !IsSha256Hex(ExternalPin))
            return false;
        std::string expected = "schema=1\napproval=";
        expected.append(Approval);
        expected.append("\nnative_sha256=").append(NativePin);
        expected.append("\nexternal_sha256=").append(ExternalPin);
        expected.append(ReceiptEnabled ? "\nreceipt=on\n" : "\nreceipt=off\n");
#endif
        const SFile file{::open(ManifestPath, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
        if (file.Fd < 0 || ::fstat(file.Fd, &stamp) != 0 || !ProtectedFile(stamp) ||
            stamp.st_size > static_cast<off_t>(host::capacity::MaxApprovalBytes))
            return false;
        const auto size = static_cast<std::size_t>(stamp.st_size);
        std::array<char, host::capacity::MaxApprovalBytes> bytes{};
        std::size_t used = 0;
        while (used < size)
        {
            const auto count = ::read(file.Fd, bytes.data() + used, size - used);
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0)
                return false;
            used += static_cast<std::size_t>(count);
        }
        if (!CurrentFile(ManifestPath, stamp))
            return false;
        const std::string_view data{bytes.data(), used};
#if defined(UE_CAPACITY_PREBUILT)
        struct stat running{};
        if (::stat("/proc/self/exe", &running) != 0 || !CurrentFile(HostPath, running))
            return false;
        const auto image = ue::extension::detail::NativeFile::Prepare(HostPath);
        if (!image || !CurrentFile(HostPath, running))
            return false;
        const auto approval = host::capacity::ReadApproval(
            data, {UE_CAPACITY_REVISION, image->Digest(), NativePin, ExternalPin,
                   std::to_string(::getuid())});
        if (!approval)
            return false;
        receipt = approval->Receipt;
        return true;
#else
        receipt = ReceiptEnabled;
        return data == expected;
#endif
    }

    bool VerifyArtifact(const char* path, std::string_view pin, struct stat& stamp) noexcept
    {
        const SFile file{::open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
        if (file.Fd < 0 || ::fstat(file.Fd, &stamp) != 0 || !ProtectedFile(stamp) ||
            stamp.st_size > static_cast<off_t>(MaximumArtifactBytes))
            return false;
        const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> hash{EVP_MD_CTX_new(),
                                                                           &EVP_MD_CTX_free};
        if (!hash || EVP_DigestInit_ex(hash.get(), EVP_sha256(), nullptr) != 1)
            return false;
        std::array<unsigned char, 16384> bytes{};
        std::size_t remaining = static_cast<std::size_t>(stamp.st_size);
        while (remaining)
        {
            const auto count = ::read(file.Fd, bytes.data(), std::min(bytes.size(), remaining));
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0)
                return false;
            const auto size = static_cast<std::size_t>(count);
            if (EVP_DigestUpdate(hash.get(), bytes.data(), size) != 1)
                return false;
            remaining -= size;
        }
        ue::extension::detail::DigestBytes digest{};
        unsigned int length = 0;
        if (EVP_DigestFinal_ex(hash.get(), digest.data(), &length) != 1 || length != digest.size())
            return false;
        const auto text = ue::extension::detail::ToHex(digest);
        return std::string_view{text.data(), text.size()} == pin && CurrentFile(path, stamp);
    }

    struct SPlatform
    {
        const std::filesystem::path Directory{Root};
        const std::filesystem::path Module{NativePath};
        const std::filesystem::path Producer{ExternalPath};
        bool Receipt = false;
#if defined(UE_CAPACITY_PREBUILT)
        struct stat Image{};
#endif
        struct stat Manifest{};
        struct stat Native{};
        struct stat External{};
        const std::filesystem::path Target{ReceiptPath};

        bool Current() const noexcept
        {
#if defined(UE_CAPACITY_PREBUILT)
            if (!CurrentFile(HostPath, Image))
                return false;
#endif
            return TrustedEnvironment() && CurrentFile(ManifestPath, Manifest) &&
                   CurrentFile(NativePath, Native) && CurrentFile(ExternalPath, External);
        }

        bool ReceiptAllowed() const noexcept
        {
            struct stat status{};
            return Receipt && Current() && ::lstat(ReceiptDirectory, &status) == 0 &&
                   S_ISDIR(status.st_mode) && status.st_uid == ::getuid() &&
                   (status.st_mode & 0777) == 0700;
        }

        bool VerifyLaunch() const noexcept
        {
            struct stat verified{};
            return VerifyArtifact(ExternalPath, ExternalPin, verified) &&
                   SameStamp(verified, External);
        }

        const char* InitialRefusal(std::string_view native, std::string_view external)
        {
            if (!TrustedEnvironment())
                return "environment";
#if defined(UE_CAPACITY_PREBUILT)
            if (::stat("/proc/self/exe", &Image) != 0 || !CurrentFile(HostPath, Image))
                return "image";
#endif
            if (!ReadApprovedManifest(Manifest, Receipt))
                return "manifest";
            if (!VerifyArtifact(NativePath, native, Native))
                return "native_artifact";
            if (!VerifyArtifact(ExternalPath, external, External))
                return "external_artifact";
            if (!Current())
                return "changed";
            return nullptr;
        }
    };
#endif

    struct SDeployment : SPlatform
    {
        const ExtensionMetadata* Metadata = nullptr;
        const host::SOffer* Blocks = nullptr;
        const host::SOffer* Capacity = nullptr;
        const host::SOffer* Record = nullptr;
        std::uint64_t Child = 0;
    };

    bool AdmitNative(const ExtensionMetadata& metadata, void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        return deployment && deployment->Metadata && deployment->Current() &&
               deployment->Metadata->Matches(metadata);
    }

    ETrustDecision TrustNative(const ExtensionMetadata& metadata, const SHostEvidence& observed,
                               void* context) noexcept
    {
        return AdmitNative(metadata, context) && observed.ObservedMetadata &&
                       observed.ObservedMetadata->Matches(metadata) &&
                       observed.ObservedSha256 == NativePin
                   ? ETrustDecision::Approved
                   : ETrustDecision::Denied;
    }

    bool Location(ENativeEnvironmentStage, const ExtensionMetadata& metadata,
                  const std::filesystem::path& path, void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        return deployment && path.native() == deployment->Module.native() &&
               AdmitNative(metadata, context);
    }

    bool ExactProcess(const SProcessSpecification& spec, const SDeployment& deployment) noexcept
    {
        return spec.Executable.native() == deployment.Producer.native() &&
               spec.WorkingDirectory.native() == deployment.Directory.native() &&
               spec.Arguments.empty() && spec.Environment.empty();
    }

    bool TrustProcess(const SProcessSpecification& spec, EProcessAdmissionPhase phase,
                      void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        if (!deployment || !ExactProcess(spec, *deployment) || !deployment->Current())
            return false;
        if (phase == EProcessAdmissionPhase::Launch)
            return deployment->VerifyLaunch();
        return phase == EProcessAdmissionPhase::Preparation;
    }

    bool ProcessEnvironment(const SProcessSpecification& spec, EProcessAdmissionPhase,
                            void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        return deployment && ExactProcess(spec, *deployment) && deployment->Current();
    }

    bool AuthorizeProcess(const SProcessSpecification& spec, EProcessAdmissionPhase phase,
                          void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        if (!deployment || !ExactProcess(spec, *deployment))
            return false;
        // Exact-child abandonment was approved before launch. Do not require
        // the artifact to remain trusted in order to clean up that child.
        if (phase == EProcessAdmissionPhase::Abandonment ||
            phase == EProcessAdmissionPhase::Termination)
            return true;
        return deployment->Current();
    }

    bool Transfer(const SProcessSpecification& spec, const boundary::LocalEndpoint& endpoint,
                  void* context) noexcept
    {
        return endpoint.HasValue() &&
               ProcessEnvironment(spec, EProcessAdmissionPhase::EndpointTransfer, context);
    }

    bool Session(const ExternalProcess& child, const ExtensionId& origin,
                 const contributions::ContributionDescriptor* contribution,
                 ESessionAdmissionPhase phase, void* context) noexcept
    {
        auto* deployment = static_cast<SDeployment*>(context);
        if (!deployment || !deployment->Current() || !child.Id() ||
            origin.Text() != "ue.capacity.external")
            return false;
        if (phase == ESessionAdmissionPhase::Negotiation)
        {
            // V1 rechecks negotiation after receiving the catalog. Only
            // the same already-admitted child may pass that second check.
            if (contribution || (deployment->Child && deployment->Child != child.Id()))
                return false;
            deployment->Child = child.Id();
            return true;
        }
        if (deployment->Child != child.Id() || !contribution)
            return false;
        const auto id = contribution->Id().Text();
        if (phase == ESessionAdmissionPhase::Effect)
            return id == "ue.capacity.record" && deployment->ReceiptAllowed();
        return phase == ESessionAdmissionPhase::Invocation &&
               (id == "ue.capacity.byte_capacity" || id == "ue.capacity.record");
    }

    bool AllowCall(const host::SOffer& offer, std::uint64_t input, void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        return deployment && deployment->Current() &&
               (&offer == deployment->Blocks || &offer == deployment->Capacity ||
                (&offer == deployment->Record && input % 4096 == 0 &&
                 deployment->ReceiptAllowed()));
    }

    bool ExactOffer(const host::SPlanNode& node, const host::SOffer& offer) noexcept
    {
        const auto& contract = offer.Contract.Signature().Descriptor();
        return node.Offer && node.Definition.empty() && node.Offer->Contribution == offer.Id &&
               VersionsEqual(node.Offer->ContributionVersion, offer.Version) &&
               node.Offer->Contract == contract.Id() &&
               VersionsEqual(node.Offer->ContractVersion, contract.Version());
    }

    bool AllowPlan(const host::SCompositionPlan& plan, std::uint64_t, void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        if (!deployment || !deployment->Current() || plan.Definitions.size() != 1 ||
            !VersionsEqual(plan.Version, {1, 0, 0}))
            return false;
        const bool receipt = plan.Id.Text() == "ue.capacity.receipt_plan";
        if (!receipt && plan.Id.Text() != "ue.capacity.plan")
            return false;
        if (receipt && !deployment->ReceiptAllowed())
            return false;
        const auto& definition = plan.Definitions.front();
        if (definition.Name != plan.Entry || definition.Kind != host::EPlanKind::Sequence ||
            definition.Nodes.size() != (receipt ? 3U : 2U))
            return false;
        const auto& nodes = definition.Nodes;
        return ExactOffer(nodes[0], *deployment->Blocks) && nodes[0].Input.Node.empty() &&
               ExactOffer(nodes[1], *deployment->Capacity) &&
               nodes[1].Input.Node == nodes[0].Name &&
               (!receipt || (ExactOffer(nodes[2], *deployment->Record) &&
                             nodes[2].Input.Node == nodes[1].Name)) &&
               definition.Output.Node == nodes.back().Name;
    }

    bool AllowNode(const host::SCompositionPlan& plan, std::size_t definition, std::size_t node,
                   const host::SOffer& offer, std::uint64_t input, void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        return deployment && definition == 0 && AllowPlan(plan, input, context) &&
               node < plan.Definitions.front().Nodes.size() &&
               ExactOffer(plan.Definitions.front().Nodes[node], offer) &&
               AllowCall(offer, input, context);
    }

    std::optional<host::SApprovedEffect> Approve(const host::SOffer& offer,
                                                 const authority::ProtectedOperation& operation,
                                                 const contract::ContractProperty& requirement,
                                                 void* context) noexcept
    {
        const auto* deployment = static_cast<const SDeployment*>(context);
        if (!deployment || &offer != deployment->Record || !deployment->ReceiptAllowed() ||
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
        const auto* deployment = static_cast<const SDeployment*>(context);
        if (!deployment || &offer != deployment->Record || input % 4096 != 0 ||
            !deployment->ReceiptAllowed())
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        if (const auto written = host::capacity::WriteReceipt(deployment->Target, input); !written)
            return written;
        output = input;
        return {};
    }

    int Run(int argc, std::filesystem::path::value_type** argv)
    {
        SDeployment deployment;
        const auto refusal = deployment.InitialRefusal(NativePin, ExternalPin);
#if defined(UE_CAPACITY_TEST_PINS)
        // The isolated test may observe which initial gate refused. This
        // passive diagnostic is not compiled into the production host.
        if (argc == 2 && std::string_view{argv[1]} == "--test-initial-policy")
        {
            std::puts(refusal ? refusal : "admitted");
            return 0;
        }
#endif
        if (refusal)
            return host::RunHost(argc, argv, {});

        using host::capacity::Require;
        const host::capacity::Definitions definitions;
        const auto kind = Require(ContributionKindId::Parse("ue.capacity.operation"));
        const std::array nativeOffers{
            host::SOffer{Require(ContributionId::Parse("ue.capacity.block_count")),
                         {1, 0, 0},
                         kind,
                         definitions.Blocks}};
        const std::array externalOffers{
            host::SOffer{Require(ContributionId::Parse("ue.capacity.byte_capacity")),
                         {1, 0, 0},
                         kind,
                         definitions.Capacity},
            host::SOffer{Require(ContributionId::Parse("ue.capacity.record")),
                         {1, 0, 0},
                         kind,
                         definitions.Record}};
        constexpr std::array versions{abi::AbiV1};
        const auto declared =
            ExtensionMetadata::Create(2, "ue.capacity.native", {1, 0, 0}, versions, NativePin);
        if (!declared)
            return host::RunHost(argc, argv, {});
        const auto& metadata = *declared;
        deployment.Metadata = &metadata;
        deployment.Blocks = &nativeOffers.front();
        deployment.Capacity = &externalOffers.front();
        deployment.Record = &externalOffers.back();
        const std::array modules{
            host::SModule{metadata, deployment.Module, {&metadata, NativePin}, nativeOffers}};
        const SProcessSpecification spec{deployment.Producer, deployment.Directory, {}, {}};
        const std::array sources{
            host::SExternalSource{Require(ExtensionId::Parse("ue.capacity.external")),
                                  spec,
                                  externalOffers,
                                  {TrustProcess, ProcessEnvironment, AuthorizeProcess, &deployment},
                                  {Transfer, &deployment},
                                  {Session, &deployment}}};
        const host::SProfile profile{Require(ExtensionId::Parse("ue.capacity")),
                                     modules,
                                     definitions.Views,
                                     {TrustNative, &deployment},
                                     {Location, &deployment},
                                     {AdmitNative, &deployment},
                                     {AllowCall, Approve, Perform, &deployment},
                                     {AllowPlan, AllowNode, &deployment},
                                     sources};
        return host::RunHost(argc, argv, {&profile, 1});
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    try
    {
        return Run(argc, argv);
    }
    catch (...)
    {
        // No command has been dispatched if construction or admission throws.
        return ue::host::RunHost(argc, argv, {});
    }
}
