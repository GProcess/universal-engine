#include "EnvelopeLoader.hpp"
#include "M07Integrated.hpp"
#include "NativePublicationFixture.hpp"

#include <ue/extension/NativeLifetime.hpp>

#include <algorithm>
#include <chrono>
#include <memory>
#include <new>
#include <stdexcept>

#if defined(UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace
{
    namespace loading = ue::examples::loading;

    [[maybe_unused]] TResult<void> PointAdmit(EPointAction, const SPointDefinition&,
                                              const SContributionRegistration*)
    {
        return {};
    }

    TResult<void> RefuseRenewal(EPointAction action, const SPointDefinition&,
                                const SContributionRegistration*)
    {
        static unsigned int calls = 0;
        if (action == EPointAction::Consume && ++calls == 2)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        return {};
    }

    ETrustDecision DenyTrust(const ExtensionMetadata&, const SHostEvidence&, void*) noexcept
    {
        return ETrustDecision::Denied;
    }

    bool RefuseLoad(ENativeEnvironmentStage stage, const ExtensionMetadata&,
                    const std::filesystem::path&, void*) noexcept
    {
        return stage != ENativeEnvironmentStage::Load;
    }

    TResult<void> ValidatePackage(const LoaderBytes& bytes)
    {
        if (bytes.empty() || bytes.size() > MaxLoaderPackageBytes)
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        return {};
    }

    TResult<void> ValidateArtifact(const LoaderBytes& bytes)
    {
        if (bytes.empty() || bytes.size() > MaxNativeArtifactBytes)
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        return {};
    }

    template <TResult<void> (&Validate)(const LoaderBytes&)>
    NativeRepresentation BytesRepresentation(std::string_view id)
    {
        const auto semantic =
            Take(SemanticTypeDescriptor::Create(Take(SemanticTypeId::Parse(id)), {1, 0, 0}));
        return Take(NativeRepresentation::CreateValidated<LoaderBytes, Validate>(
            Take(RepresentationDescriptor::Create(Take(RepresentationId::Parse(id)), {1, 0, 0},
                                                  semantic))));
    }

    ContractSignature LoaderSignature(const NativeRepresentation& package,
                                      const NativeRepresentation& artifact)
    {
        return Take(ContractSignature::Create(
            Take(ContractDescriptor::Create(Take(ContractId::Parse(LoaderContractIdentity)),
                                            LoaderContractVersion)),
            {Take(InformationRequirement::Create("package", std::cref(package),
                                                 EInformationPresence::Required))},
            {Take(InformationRequirement::Create("artifact", std::cref(artifact),
                                                 EInformationPresence::Required))}));
    }

    struct Loader
    {
        NativeRepresentation Package = BytesRepresentation<ValidatePackage>("demo.envelope");
        NativeRepresentation Artifact = BytesRepresentation<ValidateArtifact>("demo.artifact");
        ContractSignature Signature = LoaderSignature(Package, Artifact);
        ContractDeclarations Declarations = Take(ContractDeclarations::Create(
            std::cref(Signature.Descriptor()), {},
            {EDeclarationCoverage::Complete, EDeclarationCoverage::Complete}));
        ContractView View = Take(
            ContractView::Create(std::cref(Signature), {std::nullopt, std::cref(Declarations)}));
        ContributionDescriptor Owner = Take(ContributionDescriptor::Create(
            Take(ContributionId::Parse("demo.loader.owner")), {1, 0, 0},
            Take(ContributionKindId::Parse("demo.loading"))));
        ContributionView OwnerView = Take(ContributionView::Create(std::cref(Owner)));
        ContributionDescriptor Provider = Take(ContributionDescriptor::Create(
            Take(ContributionId::Parse("demo.loader.envelope")), {1, 0, 0},
            Take(ContributionKindId::Parse("demo.loading")),
            Take(ExtensionId::Parse("demo.static_loader"))));
        ContributionView ProviderView = Take(ContributionView::Create(std::cref(Provider), View));
        SPointDefinition Definition{
            Take(ExtensionPointId::Parse("demo.loading.envelope")), {1, 0, 0}, OwnerView, View};
        SPointDefinition OtherDefinition{
            Take(ExtensionPointId::Parse("demo.loading.other")), {1, 0, 0}, OwnerView, View};
        unsigned int Calls = 0;
        loading::SEnvelopeState State{&Artifact, &Calls};
        InvocationEndpoint Endpoint = Take(InvocationEndpoint::Create(
            ProviderView, loading::DecodeEnvelope, ValueView::Borrow(State)));
        ContributionBinding Binding = Take(ContributionBinding::Create(View, ProviderView));
        PointCatalog Catalog{{2, 2}};
        PointHandle Point = Take(Catalog.RegisterPoint(std::cref(Definition), PointAdmit));
        PointHandle Other = Take(Catalog.RegisterPoint(std::cref(OtherDefinition), PointAdmit));
        PointBinding Selected = Register();
        bool Active = true;
        bool Renew = true;

        PointBinding Register()
        {
            Check(Catalog.Associate(Point, ProviderView, EContributionAvailability::Available,
                                    PointAdmit));
            return Take(Catalog.Resolve(Point, Provider.Id(), Provider.Version()));
        }

        static bool AuthorizeProvider(ELoaderProviderStage stage, ContributionView selected,
                                      const ExtensionMetadata&, void* context) noexcept
        {
            const auto& loader = *static_cast<Loader*>(context);
            return &selected.Descriptor() == &loader.Provider && loader.Active &&
                   (stage == ELoaderProviderStage::Prepare || loader.Renew);
        }
    };

    // Test host controls a fresh build directory. No production trust or
    // path-ancestry claim is made by this fixture.
    struct Stage
    {
        std::filesystem::path Path;
        unsigned int Calls = 0;
        bool Corrupt = false;
        ActivationCoordinator* Coordinator = nullptr;
        bool ReentryRefused = false;
        Loader* Provider = nullptr;
        bool PointReentryRefused = false;

        static TResult<std::filesystem::path>
        Write(const ExtensionMetadata&, std::span<const unsigned char> bytes, void* context)
        {
            auto& stage = *static_cast<Stage*>(context);
            ++stage.Calls;
            if (stage.Coordinator != nullptr)
            {
                const auto nested = stage.Coordinator->PrepareNext(stage.Path, NativeEnvironment);
                stage.ReentryRefused = !nested && nested.error().Reason == ENativeLoadReason::Busy;
            }
            if (stage.Provider != nullptr)
            {
                const auto nested = stage.Provider->Catalog.ResolveAutomatic(stage.Provider->Point);
                stage.PointReentryRefused =
                    !nested && nested.error() == std::errc::device_or_resource_busy;
            }
            // Never replace a previously staged artifact.
            if (std::filesystem::exists(stage.Path))
                return std::unexpected(std::make_error_code(std::errc::file_exists));
            std::ofstream out{stage.Path, std::ios::binary};
            out.write(reinterpret_cast<const char*>(bytes.data()),
                      static_cast<std::streamsize>(bytes.size()));
            if (stage.Corrupt)
                out.put('x');
            out.close();
            if (!out)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return stage.Path;
        }
    };

    SLoaderPolicies Policies(Loader& loader, Stage& stage)
    {
        return {PointAdmit,
                InvokePolicy,
                {&Loader::AuthorizeProvider, &loader},
                Trust,
                Policy,
                NativeEnvironment,
                {&Stage::Write, &stage},
                ELoaderTarget::TrustedNative};
    }

    DependencyPlan MakePlan(const ExtensionMetadata& metadata)
    {
        const std::array assessments{Assess(metadata)};
        return Take(DependencyPlan::Resolve(assessments));
    }

    LoaderBytes ReadPackage(const std::filesystem::path& path)
    {
        std::ifstream input{path, std::ios::binary};
        Check(input);
        LoaderBytes bytes;
        char value = 0;
        while (input.get(value))
        {
            Check(bytes.size() < MaxLoaderPackageBytes);
            bytes.push_back(static_cast<unsigned char>(value));
        }
        Check(input.eof());
        return bytes;
    }

    std::filesystem::path Staged(const std::filesystem::path& directory, unsigned int id)
    {
#if defined(_WIN32)
        return directory / ("target-" + std::to_string(id) + ".dll");
#else
        return directory / ("target-" + std::to_string(id) + ".so");
#endif
    }

    [[maybe_unused]] void Tests(const LoaderBytes& package, const LoaderBytes& badPackage,
                                std::string_view digest, std::string_view badDigest,
                                const std::filesystem::path& directory,
                                const std::filesystem::path& marker)
    {
        Loader loader;
        auto target = Metadata("demo.loaded_target", digest);
        auto wrong = Metadata("demo.other_target", digest);
        auto self = Metadata("demo.static_loader", digest);
        const auto coordinatorOwner = std::make_unique<ActivationCoordinator>(MakePlan(target));
        auto& coordinator = *coordinatorOwner;
        Stage stage{Staged(directory, 0)};
        auto policies = Policies(loader, stage);
        auto load = [&](const LoaderBytes& bytes, const ExtensionMetadata& metadata,
                        const SHostEvidence& evidence, SLoaderPolicies p)
        {
            return ExtensionLoading::Load(coordinator, loader.Catalog, loader.Point,
                                          loader.Selected, loader.Endpoint, bytes, metadata,
                                          evidence, p);
        };
        const auto prior = Marker(marker);
        Check(!load(package, wrong, Evidence(wrong), policies));
        Check(!load(package, target, Evidence(wrong), policies));
        Check(!load(package, target, {}, policies));
        auto denied = policies;
        denied.Target = ELoaderTarget::Untrusted;
        Check(!load(package, target, Evidence(target), denied));
        denied = policies;
        denied.Point = nullptr;
        Check(!load(package, target, Evidence(target), denied));
        denied = policies;
        denied.TargetAdmission = {};
        Check(!load(package, target, Evidence(target), denied));
        denied = policies;
        denied.TargetTrust = {};
        Check(!load(package, target, Evidence(target), denied));
        denied = policies;
        denied.TargetTrust = {&DenyTrust, nullptr};
        Check(!load(package, target, Evidence(target), denied));
        denied = policies;
        denied.Invocation = {};
        Check(!load(package, target, Evidence(target), denied));
        {
            constexpr std::array unsupported{ue::abi::SAbiVersion{99, 0}};
            auto incompatible = Take(ExtensionMetadata::Create(2, "demo.unknown_abi", {1, 0, 0},
                                                               unsupported, digest, {}));
            const auto unsupportedCoordinatorOwner =
                std::make_unique<ActivationCoordinator>(MakePlan(incompatible));
            auto& unsupportedCoordinator = *unsupportedCoordinatorOwner;
            Check(!ExtensionLoading::Load(unsupportedCoordinator, loader.Catalog, loader.Point,
                                          loader.Selected, loader.Endpoint, package, incompatible,
                                          Evidence(incompatible), policies));
        }
        {
            auto prerequisite = Metadata("demo.prerequisite", digest);
            const std::array dependencies{
                SDependencyDeclaration{"demo.prerequisite",
                                       EDependencyKind::Required,
                                       {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
            auto dependent = Metadata("demo.dependent", digest, dependencies);
            const std::array assessments{Assess(dependent), Assess(prerequisite)};
            const auto orderedOwner =
                std::make_unique<ActivationCoordinator>(Take(DependencyPlan::Resolve(assessments)));
            auto& ordered = *orderedOwner;
            Check(!ExtensionLoading::Load(ordered, loader.Catalog, loader.Point, loader.Selected,
                                          loader.Endpoint, package, dependent, Evidence(dependent),
                                          policies));
        }
        loader.Active = false;
        Check(!load(package, target, Evidence(target), policies));
        loader.Active = true;
        Check(!ExtensionLoading::Load(coordinator, loader.Catalog, loader.Other, loader.Selected,
                                      loader.Endpoint, package, target, Evidence(target),
                                      policies));
        {
            const auto recursiveOwner = std::make_unique<ActivationCoordinator>(MakePlan(self));
            auto& recursive = *recursiveOwner;
            Check(!ExtensionLoading::Load(recursive, loader.Catalog, loader.Point, loader.Selected,
                                          loader.Endpoint, package, self, Evidence(self),
                                          policies));
        }
        Check(loader.Calls == 0 && stage.Calls == 0 && Marker(marker) == prior);

        auto truncated = package;
        truncated.pop_back();
        const auto invalid = load(truncated, target, Evidence(target), policies);
        Check(!invalid && invalid.error().ProviderCalled && invalid.error().Invocation &&
              !invalid.error().TargetCodeMayHaveRun());
        auto malformed = package;
        malformed.front() = 0;
        Check(!load(malformed, target, Evidence(target), policies));
        LoaderBytes oversized(MaxLoaderPackageBytes + 1);
        Check(!load(oversized, target, Evidence(target), policies));
        auto corrupt = package;
        corrupt.back() ^= 1U;
        const auto mismatch = load(corrupt, target, Evidence(target), policies);
        Check(!mismatch && mismatch.error().Phase == EExtensionLoadPhase::Integrity &&
              mismatch.error().ProviderCalled && !mismatch.error().TargetCodeMayHaveRun());
        Check(stage.Calls == 0 && Marker(marker) == prior);

        stage.Corrupt = true;
        const auto corruptStage = load(package, target, Evidence(target), policies);
        Check(!corruptStage && corruptStage.error().Native &&
              corruptStage.error().Native->Reason == ENativeLoadReason::DigestMismatch &&
              !corruptStage.error().TargetCodeMayHaveRun());
        stage.Corrupt = false;
        stage.Path = Staged(directory, 1);
        loader.Renew = false;
        const auto expired = load(package, target, Evidence(target), policies);
        Check(!expired && expired.error().Native &&
              expired.error().Native->Reason == ENativeLoadReason::TrustRefused &&
              !expired.error().TargetCodeMayHaveRun());
        Check(Marker(marker) == prior);
        loader.Renew = true;
        stage.Path = Staged(directory, 2);
        denied = policies;
        denied.Point = &RefuseRenewal;
        const auto pointExpired = load(package, target, Evidence(target), denied);
        Check(!pointExpired && pointExpired.error().ProviderCalled &&
              pointExpired.error().Phase == EExtensionLoadPhase::ProviderAdmission &&
              !pointExpired.error().TargetCodeMayHaveRun());
        stage.Path = Staged(directory, 4);
        denied = policies;
        denied.Environment = {&RefuseLoad, nullptr};
        const auto environmentDenied = load(package, target, Evidence(target), denied);
        Check(!environmentDenied && environmentDenied.error().Native &&
              environmentDenied.error().Native->Reason == ENativeLoadReason::EnvironmentRefused &&
              !environmentDenied.error().TargetCodeMayHaveRun());
        Check(Marker(marker) == prior);
        stage.Path = Staged(directory, 5);
        stage.Coordinator = &coordinator;
        stage.Provider = &loader;
        const auto index = Take(load(package, target, Evidence(target), policies));
        Check(stage.ReentryRefused && stage.PointReentryRefused &&
              coordinator.State(index) == EActivationState::Loaded);
        Check(Marker(marker) == prior + "XB");
        Definitions definitions;
        NativePublication publication{coordinator};
        NativeLifetime lifetime{coordinator};
        Check(!publication.Publish(index, definitions.Views, Evidence(target), Trust, Policy));
        Check(coordinator.Activate(index, Evidence(target), Trust, Policy));
        Check(publication.Publish(index, definitions.Views, Evidence(target), Trust, Policy));
        {
            auto lease =
                Take(publication.Acquire(Take(ContributionId::Parse("demo.scalar")), {1, 0, 0}));
            const auto binding = Take(ContributionBinding::Create(definitions.Pure, *lease.View()));
            // The downstream chain receives the actual native output, with
            // the publication lease retained throughout the chain.
            for (const std::uint64_t value : {41U, 43U})
            {
                const auto result =
                    publication.Invoke(binding, Inputs(definitions, value), Evidence(target), Trust,
                                       Policy, InvokePolicy);
                Check(OutputIs(result, value + 1));
                const auto* scalar =
                    result->Find("output")->Value.NativeView().TryGet<std::uint64_t>();
                Check(scalar != nullptr);
                ue::examples::m07::Run(*scalar, value == 41, false, "qualified");
            }
            std::cout << "M07 integrated scenario: OK\n";
            Check(lifetime.Quiesce(index, Evidence(target), Trust, Policy));
            Check(!lifetime.Finish(index, Evidence(target), Trust, {Policy, Policy}));
        }
        const auto retired =
            Take(lifetime.Finish(index, Evidence(target), Trust, {Policy, Policy}));
        Check(retired.InstanceReleased && coordinator.State(index) == EActivationState::Retired);
        Check(Marker(marker) == prior + "XBAQDDIILDR");

        auto bad = Metadata("demo.bad_target", badDigest);
        const auto failureCoordinatorOwner = std::make_unique<ActivationCoordinator>(MakePlan(bad));
        auto& failureCoordinator = *failureCoordinatorOwner;
        stage.Coordinator = nullptr;
        stage.Provider = nullptr;
        stage.Path = Staged(directory, 3);
        const auto before = Marker(marker);
        const auto failed = ExtensionLoading::Load(failureCoordinator, loader.Catalog, loader.Point,
                                                   loader.Selected, loader.Endpoint, badPackage,
                                                   bad, Evidence(bad), policies);
        Check(!failed && failed.error().Native && failed.error().TargetCodeMayHaveRun() &&
              failed.error().Native->Reason == ENativeLoadReason::AbiFailure);
        Check(Marker(marker) == before + "XB");
        const auto attempted = loader.Calls;
        Check(!ExtensionLoading::Load(failureCoordinator, loader.Catalog, loader.Point,
                                      loader.Selected, loader.Endpoint, badPackage, bad,
                                      Evidence(bad), policies));
        Check(loader.Calls == attempted);
        Check(loader.Catalog.WithdrawAssociation(loader.Point, loader.Provider.Id(),
                                                 loader.Provider.Version(), PointAdmit));
        const auto fresh = loader.Register();
        const auto otherOwner = std::make_unique<ActivationCoordinator>(MakePlan(target));
        auto& other = *otherOwner;
        Check(!ExtensionLoading::Load(other, loader.Catalog, loader.Point, loader.Selected,
                                      loader.Endpoint, package, target, Evidence(target),
                                      policies));
        Check(loader.Calls == attempted);
        Check(loader.Catalog.SetAvailability(loader.Point, loader.Provider.Id(),
                                             loader.Provider.Version(),
                                             EContributionAvailability::Unavailable, PointAdmit));
        Check(!ExtensionLoading::Load(other, loader.Catalog, loader.Point, fresh, loader.Endpoint,
                                      package, target, Evidence(target), policies));
        Check(loader.Calls == attempted);
    }

#if defined(UE_EXTENSION_LOADING_BENCHMARK) || defined(UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK)
    // Prepared selection versus a fixed, already admitted static provider.
    // The reference repeats the same decoding, output, digest, staging and
    // native protection/trust checks; setup and post-load verification excluded.
    bool Reference(ActivationCoordinator& coordinator, Loader& loader, Stage& stage,
                   const LoaderBytes& package, const ExtensionMetadata& target)
    {
        auto policies = Policies(loader, stage);
        const SContributionRegistration registration{loader.ProviderView,
                                                     EContributionAvailability::Available};
        if (!PointAdmit(EPointAction::Consume, loader.Definition, &registration) ||
            !Loader::AuthorizeProvider(ELoaderProviderStage::Prepare, loader.ProviderView, target,
                                       &loader))
            return false;
        auto copy = target.Clone();
        if (!copy ||
            !TrustAssessment::Evaluate(std::move(*copy), Evidence(target), Trust).IsApproved() ||
            !Authorize(target, nullptr))
            return false;
        const std::array inputs{SNamedArgument{
            "package", Take(SemanticValueView::Bind(loader.Package, ValueView::Borrow(package)))}};
        const auto result = Invoke(loader.Binding, loader.Endpoint, inputs, InvokePolicy);
        if (!result)
            return false;
        const auto* bytes = result->Find("artifact")->Value.NativeView().TryGet<LoaderBytes>();
        if (!bytes)
            return false;
        const auto digest = native::HashLoaderArtifact(*bytes);
        if (!digest || std::string_view{digest->data(), digest->size()} != target.DeclaredSha256())
            return false;
        auto path = Stage::Write(target, *bytes, &stage);
        if (!path)
            return false;
        auto prepared = coordinator.PrepareNext(*path, policies.Environment);
        if (!prepared || !PointAdmit(EPointAction::Consume, loader.Definition, &registration) ||
            !loader.Endpoint.CheckBinding(loader.Binding) ||
            !Loader::AuthorizeProvider(ELoaderProviderStage::AdmitTarget, loader.ProviderView,
                                       target, &loader) ||
            !Authorize(target, nullptr))
            return false;
        return coordinator.LoadNext(std::move(*prepared), target, Trust, NativeEnvironment)
            .has_value();
    }

    struct Measurements
    {
        std::array<double, 7> Time{};
        std::uint64_t Allocations = 0;
        std::uint64_t Bytes = 0;
        std::uint64_t Frees = 0;
    };

    template <typename Operation>
    void Measure(Operation operation, Measurements& result, std::size_t sample)
    {
#if defined(UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK)
        (void)sample;
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            Check(operation());
        }
        result.Allocations += stats.Allocations;
        result.Bytes += stats.RequestedBytes;
        result.Frees += stats.Deallocations;
#else
        const auto start = std::chrono::steady_clock::now();
        Check(operation());
        result.Time[sample] =
            std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                .count();
#endif
    }

    void Report(std::string_view name, Measurements& result)
    {
#if defined(UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK)
        std::cout << name << " allocations=" << result.Allocations << " bytes=" << result.Bytes
                  << " frees=" << result.Frees << '\n';
#else
        std::ranges::sort(result.Time);
        std::cout << name << " median_us=" << result.Time[3] << '\n';
#endif
    }

    void CompleteBenchmark(ActivationCoordinator& coordinator, const ExtensionMetadata& target,
                           bool fixed, unsigned int sample)
    {
        Definitions definitions;
        NativePublication publication{coordinator};
        NativeLifetime lifetime{coordinator};
        Check(coordinator.Activate(0, Evidence(target), Trust, Policy));
        Check(publication.Publish(0, definitions.Views, Evidence(target), Trust, Policy));
        {
            auto lease =
                Take(publication.Acquire(Take(ContributionId::Parse("demo.scalar")), {1, 0, 0}));
            const auto binding = Take(ContributionBinding::Create(definitions.Pure, *lease.View()));
            const std::uint64_t value = sample % 2 == 0 ? 41U : 43U;
            const auto result = publication.Invoke(binding, Inputs(definitions, value),
                                                   Evidence(target), Trust, Policy, InvokePolicy);
            Check(OutputIs(result, value + 1));
            const auto* scalar = result->Find("output")->Value.NativeView().TryGet<std::uint64_t>();
            Check(scalar != nullptr);
            ue::examples::m07::Run(*scalar, false, fixed,
                                   fixed ? "fixed-loader-control" : "selected-recursive");
            Check(lifetime.Quiesce(0, Evidence(target), Trust, Policy));
            Check(!lifetime.Finish(0, Evidence(target), Trust, {Policy, Policy}));
        }
        Check(Take(lifetime.Finish(0, Evidence(target), Trust, {Policy, Policy})).InstanceReleased);
    }

    void Benchmark(const LoaderBytes& package, std::string_view digest,
                   const std::filesystem::path& directory, const std::filesystem::path& marker)
    {
#if defined(UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope tracking{control};
            void* allocation = ::operator new(32);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.RequestedBytes == 32 &&
              control.Deallocations == 1);
#endif
        Loader loader;
        auto target = Metadata("demo.benchmark_target", digest);
        Measurements reference{}, engine{};
        const auto prior = Marker(marker);
        for (unsigned int i = 0; i < 7; ++i)
        {
            ActivationCoordinator a{MakePlan(target)}, b{MakePlan(target)};
            Stage first{Staged(directory, 2 * i)}, second{Staged(directory, 2 * i + 1)};
            auto direct = [&] { return Reference(a, loader, first, package, target); };
            auto mediated = [&]
            {
                return ExtensionLoading::Load(b, loader.Catalog, loader.Point, loader.Selected,
                                              loader.Endpoint, package, target, Evidence(target),
                                              Policies(loader, second))
                    .has_value();
            };
            if (i % 2 == 0)
            {
                Measure(direct, reference, i);
                Measure(mediated, engine, i);
            }
            else
            {
                Measure(mediated, engine, i);
                Measure(direct, reference, i);
            }
            Check(a.State(0) == EActivationState::Loaded && b.State(0) == EActivationState::Loaded);
            // Complete each measured load with the actual downstream chain.
            // Alternate order; phase metrics exclude construction/setup.
            if (i % 2 == 0)
            {
                CompleteBenchmark(a, target, true, i);
                CompleteBenchmark(b, target, false, i);
            }
            else
            {
                CompleteBenchmark(b, target, false, i);
                CompleteBenchmark(a, target, true, i);
            }
        }
        std::string expected = prior;
        for (unsigned int i = 0; i < 7; ++i)
            expected += "XBXBAQDDILDRAQDDILDR";
        // Both modules are loaded before activation. Each then publishes,
        // invokes, quiesces and retires independently.
        Check(loader.Calls == 14 && Marker(marker) == expected);
        Report("Direct checked envelope loading (7)", reference);
        Report("Extension point envelope loading (7)", engine);
    }
#endif
} // namespace

int main(int argc, char** argv)
{
    try
    {
        if (argc == 4 && std::string_view{argv[1]} == "--pack")
        {
            const auto artifact = ReadPackage(argv[2]);
            Check(!artifact.empty() && artifact.size() <= MaxNativeArtifactBytes);
            std::ofstream output{argv[3], std::ios::binary};
            const std::array<unsigned char, 5> magic{'U', 'E', 'P', 'K', 1};
            output.write(reinterpret_cast<const char*>(magic.data()),
                         static_cast<std::streamsize>(magic.size()));
            const auto size = static_cast<std::uint32_t>(artifact.size());
            for (unsigned int i = 0; i < 4; ++i)
                output.put(static_cast<char>((size >> (8 * i)) & 255U));
            output.write(reinterpret_cast<const char*>(artifact.data()),
                         static_cast<std::streamsize>(artifact.size()));
            output.close();
            return output ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (argc != 7)
            return EXIT_FAILURE;
        const auto package = ReadPackage(argv[1]);
#if defined(UE_EXTENSION_LOADING_BENCHMARK) || defined(UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK)
        Benchmark(package, argv[2], argv[5], argv[6]);
#else
        Tests(package, ReadPackage(argv[3]), argv[2], argv[4], argv[5], argv[6]);
#endif
        std::cout << "Extension-provided loading: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
