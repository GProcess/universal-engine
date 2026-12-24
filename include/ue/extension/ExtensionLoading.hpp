#pragma once

#include <ue/extension/Activation.hpp>
#include <ue/extension/ExtensionPoints.hpp>

#include <array>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

namespace ue::extension
{
    // Initial trusted-native loading profile. Bytes are data, never an
    // executable handle or a claim that a target has been admitted.
    using LoaderBytes = std::vector<unsigned char>;
    inline constexpr std::size_t MaxLoaderPackageBytes = MaxNativeArtifactBytes + 4096;
    inline constexpr std::string_view LoaderContractIdentity = "ue.loader.artifact";
    inline constexpr SVersion LoaderContractVersion{1, 0, 0};

    enum class ELoaderTarget
    {
        Untrusted,
        TrustedNative
    };

    enum class ELoaderProviderStage
    {
        Prepare,
        AdmitTarget
    };

    // Host-owned policy attests the exact admitted provider, its current
    // active state, trust and applicable live lease. It must keep those
    // conditions valid through callbacks, result destruction and native load.
    using LoaderProviderAuthorization = bool (*)(ELoaderProviderStage,
                                                 contributions::ContributionView,
                                                 const ExtensionMetadata&, void*) noexcept;

    struct SLoaderProviderPolicy
    {
        LoaderProviderAuthorization Authorize = nullptr;
        void* Context = nullptr;
    };

    // Host-selected staging only. The host owns the protected destination
    // and its lifetime; no path or filesystem operation comes from the
    // provider. Existing NativeFile preparation independently hashes the
    // protected object. On Windows retain the path until native release.
    using LoaderStagingOperation = TResult<std::filesystem::path> (*)(
        const ExtensionMetadata&, std::span<const unsigned char>, void*);

    struct SLoaderStaging
    {
        LoaderStagingOperation Write = nullptr;
        void* Context = nullptr;
    };

    struct SLoaderPolicies
    {
        PointAdmissionOperation Point = nullptr;
        invocation::SInvocationPolicy Invocation;
        SLoaderProviderPolicy Provider;
        STrustPolicy TargetTrust;
        SActivationPolicy TargetAdmission;
        SNativeEnvironmentPolicy Environment;
        SLoaderStaging Staging;
        ELoaderTarget Target = ELoaderTarget::Untrusted;
    };

    enum class EExtensionLoadPhase
    {
        Selection,
        ProviderAdmission,
        Preparation,
        Integrity,
        Staging,
        TargetAdmission,
        NativeLoad
    };

    struct SExtensionLoadFailure
    {
        EExtensionLoadPhase Phase;
        std::error_code Error;
        bool ProviderCalled = false;
        std::optional<invocation::SInvocationFailure> Invocation;
        std::optional<SNativeLoadFailure> Native;

        [[nodiscard]] bool TargetCodeMayHaveRun() const noexcept
        {
            return Native && Native->NativeCodeMayHaveRun();
        }
    };

    using ExtensionLoadResult = std::expected<std::size_t, SExtensionLoadFailure>;

    namespace detail
    {
        // Hash returned data independently, before the host stages it.
        [[nodiscard]] inline TResult<DigestText>
        HashLoaderArtifact(std::span<const unsigned char> bytes) noexcept
        {
            if (bytes.empty() || bytes.size() > MaxNativeArtifactBytes)
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
#if defined(_WIN32)
            SNativeHash hash;
            DigestBytes digest{};
            if (::BCryptOpenAlgorithmProvider(&hash.Algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
                                              0) < 0 ||
                ::BCryptCreateHash(hash.Algorithm, &hash.Hash, nullptr, 0, nullptr, 0, 0) < 0 ||
                ::BCryptHashData(hash.Hash, const_cast<unsigned char*>(bytes.data()),
                                 static_cast<ULONG>(bytes.size()), 0) < 0 ||
                ::BCryptFinishHash(hash.Hash, digest.data(), static_cast<ULONG>(digest.size()), 0) <
                    0)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return ToHex(digest);
#elif defined(__linux__)
            DigestBytes digest{};
            unsigned int length = 0;
            if (::EVP_Digest(bytes.data(), bytes.size(), digest.data(), &length, ::EVP_sha256(),
                             nullptr) != 1 ||
                length != digest.size())
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return ToHex(digest);
#else
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
#endif
        }

        [[nodiscard]] inline bool LoaderProfile(contract::ContractView view) noexcept
        {
            if (!view.CheckAssociations())
                return false;
            const auto& signature = view.Signature();
            const auto& descriptor = signature.Descriptor();
            const auto inputs = signature.Inputs();
            const auto outputs = signature.Outputs();
            return descriptor.Id().Text() == LoaderContractIdentity &&
                   information::VersionsEqual(descriptor.Version(), LoaderContractVersion) &&
                   inputs.size() == 1 && outputs.size() == 1 &&
                   inputs.front().Name() == "package" && outputs.front().Name() == "artifact" &&
                   inputs.front().IsRequired() && outputs.front().IsRequired() &&
                   inputs.front().Representation()->NativeType() != nullptr &&
                   outputs.front().Representation()->NativeType() != nullptr &&
                   *inputs.front().Representation()->NativeType() == typeid(LoaderBytes) &&
                   *outputs.front().Representation()->NativeType() == typeid(LoaderBytes);
        }

        [[nodiscard]] inline SExtensionLoadFailure
        LoadingFailure(EExtensionLoadPhase phase, std::error_code error,
                       bool providerCalled = false) noexcept
        {
            return {phase,
                    error ? error : make_error_code(EErrorCode::InvalidState),
                    providerCalled,
                    {},
                    {}};
        }
    } // namespace detail

    // No new native execution route. Both the exact point scope and the
    // existing activation coordinator remain gated through this synchronous
    // operation. A provider cannot select the target or obtain its handles.
    class ExtensionLoading final
    {
    public:
        [[nodiscard]] static ExtensionLoadResult
        Load(ActivationCoordinator& coordinator, PointCatalog& catalog, const PointHandle& point,
             const PointBinding& selected, const invocation::InvocationEndpoint& endpoint,
             const LoaderBytes& package, const ExtensionMetadata& target,
             const SHostEvidence& observation, SLoaderPolicies policies)
        {
            using enum EExtensionLoadPhase;
            using detail::LoadingFailure;
            const ActivationCoordinator::BusyScope guard{coordinator.Busy_};
            if (!guard.Acquired)
                return std::unexpected(LoadingFailure(
                    Selection, std::make_error_code(std::errc::device_or_resource_busy)));
            const auto* candidate = coordinator.Loader_.NextCandidate();
            if (coordinator.RemovalStarted_ || candidate == nullptr ||
                !candidate->Matches(target) ||
                !std::ranges::any_of(candidate->AbiVersions(), abi::IsKnownAbiVersion))
                return std::unexpected(
                    LoadingFailure(Selection, make_error_code(EErrorCode::InvalidState)));
            if (package.empty() || package.size() > MaxLoaderPackageBytes)
                return std::unexpected(
                    LoadingFailure(Selection, std::make_error_code(std::errc::value_too_large)));
            if (policies.Target != ELoaderTarget::TrustedNative || policies.Point == nullptr ||
                policies.Provider.Authorize == nullptr ||
                policies.TargetAdmission.Authorize == nullptr ||
                policies.TargetTrust.Evaluate == nullptr ||
                policies.Environment.Evaluate == nullptr || policies.Staging.Write == nullptr)
                return std::unexpected(LoadingFailure(
                    TargetAdmission, std::make_error_code(std::errc::permission_denied)));

            auto result = catalog.ConsumeAt<ExtensionLoadResult>(
                point, selected, policies.Point,
                [&](const contributions::ContributionBinding& binding,
                    const auto& renewPoint) -> TResult<ExtensionLoadResult>
                {
                    const auto provider = binding.Contribution();
                    const auto& origin = provider.Descriptor().Origin();
                    if (!detail::LoaderProfile(binding.RequestedContract()) ||
                        !endpoint.CheckBinding(binding) || !origin || *origin == target.Id())
                        return ExtensionLoadResult{std::unexpected(LoadingFailure(
                            ProviderAdmission, std::make_error_code(std::errc::invalid_argument)))};
                    if (!policies.Provider.Authorize(ELoaderProviderStage::Prepare, provider,
                                                     target, policies.Provider.Context))
                        return ExtensionLoadResult{std::unexpected(
                            LoadingFailure(ProviderAdmission,
                                           std::make_error_code(std::errc::permission_denied)))};

                    auto copy = target.Clone();
                    if (!copy ||
                        !TrustAssessment::Evaluate(std::move(*copy), observation,
                                                   policies.TargetTrust)
                             .IsApproved() ||
                        !policies.TargetAdmission.Authorize(target,
                                                            policies.TargetAdmission.Context))
                        return ExtensionLoadResult{std::unexpected(LoadingFailure(
                            TargetAdmission, std::make_error_code(std::errc::permission_denied)))};

                    const auto& requirement =
                        binding.RequestedContract().Signature().Inputs().front();
                    const auto input = information::SemanticValueView::Bind(
                        *requirement.Representation(), information::ValueView::Borrow(package));
                    if (!input)
                        return ExtensionLoadResult{
                            std::unexpected(LoadingFailure(Preparation, input.error()))};
                    const std::array arguments{contract::SNamedArgument{"package", *input}};
                    const auto output =
                        invocation::Invoke(binding, endpoint, arguments, policies.Invocation);
                    if (!output)
                    {
                        auto failure = LoadingFailure(Preparation, output.error().Error,
                                                      output.error().BehaviorCalled());
                        failure.Invocation = output.error();
                        return ExtensionLoadResult{std::unexpected(failure)};
                    }
                    const auto* artifact = output->Find("artifact");
                    const auto* bytes = artifact == nullptr
                                            ? nullptr
                                            : artifact->Value.NativeView().TryGet<LoaderBytes>();
                    if (bytes == nullptr)
                        return ExtensionLoadResult{std::unexpected(LoadingFailure(
                            Preparation, make_error_code(EErrorCode::InvalidState), true))};
                    const auto digest = detail::HashLoaderArtifact(*bytes);
                    if (!digest)
                        return ExtensionLoadResult{
                            std::unexpected(LoadingFailure(Integrity, digest.error(), true))};
                    if (std::string_view{digest->data(), digest->size()} != target.DeclaredSha256())
                        return ExtensionLoadResult{std::unexpected(LoadingFailure(
                            Integrity, std::make_error_code(std::errc::invalid_argument), true))};
                    const auto path =
                        policies.Staging.Write(target, *bytes, policies.Staging.Context);
                    if (!path)
                        return ExtensionLoadResult{
                            std::unexpected(LoadingFailure(Staging, path.error(), true))};

                    auto prepared = coordinator.Loader_.PrepareNext(*path, policies.Environment);
                    if (!prepared)
                    {
                        auto failure = LoadingFailure(
                            NativeLoad, std::make_error_code(std::errc::operation_not_supported),
                            true);
                        failure.Native = prepared.error();
                        return ExtensionLoadResult{std::unexpected(failure)};
                    }

                    // NativeLoader invokes this after its load-environment gate
                    // and before its final protection check and OS load.
                    if (const auto renewed = renewPoint(); !renewed)
                        return ExtensionLoadResult{std::unexpected(
                            LoadingFailure(ProviderAdmission, renewed.error(), true))};

                    SRenewal renewal{binding, endpoint, target, policies};
                    const auto trust = STrustPolicy{&Renew, &renewal};
                    auto loaded = coordinator.LoadNextLocked(std::move(*prepared),
                                                             *observation.ObservedMetadata, trust,
                                                             policies.Environment);
                    if (!loaded)
                    {
                        auto failure = LoadingFailure(
                            NativeLoad, std::make_error_code(std::errc::operation_not_supported),
                            true);
                        failure.Native = loaded.error();
                        return ExtensionLoadResult{std::unexpected(failure)};
                    }
                    return ExtensionLoadResult{*loaded};
                });
            if (!result)
                return std::unexpected(LoadingFailure(ProviderAdmission, result.error()));
            return std::move(*result);
        }

    private:
        struct SRenewal
        {
            const contributions::ContributionBinding& Binding;
            const invocation::InvocationEndpoint& Endpoint;
            const ExtensionMetadata& Target;
            const SLoaderPolicies& Policies;
        };

        static ETrustDecision Renew(const ExtensionMetadata& candidate,
                                    const SHostEvidence& evidence, void* context) noexcept
        {
            const auto& renewal = *static_cast<const SRenewal*>(context);
            const auto& policy = renewal.Policies;
            if (!candidate.Matches(renewal.Target) ||
                policy.TargetTrust.Evaluate(candidate, evidence, policy.TargetTrust.Context) !=
                    ETrustDecision::Approved ||
                !renewal.Endpoint.CheckBinding(renewal.Binding) ||
                !policy.Provider.Authorize(ELoaderProviderStage::AdmitTarget,
                                           renewal.Binding.Contribution(), candidate,
                                           policy.Provider.Context) ||
                !policy.TargetAdmission.Authorize(candidate, policy.TargetAdmission.Context))
                return ETrustDecision::Denied;
            return ETrustDecision::Approved;
        }
    };
} // namespace ue::extension
