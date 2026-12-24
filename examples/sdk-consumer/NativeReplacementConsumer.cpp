#include "NativePublicationFixture.hpp"

#include <ue/extension/NativeReplacement.hpp>

#include <optional>
#include <memory>

#if defined(UE_NATIVE_REPLACEMENT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#elif defined(UE_NATIVE_REPLACEMENT_BENCHMARK)
#include <chrono>
#endif

namespace
{
    static_assert(!std::is_copy_constructible_v<NativeReplacement>);
    static_assert(!std::is_move_constructible_v<NativeReplacement>);
    static_assert(!std::is_copy_constructible_v<SReplacementLease>);
    static_assert(std::is_nothrow_move_constructible_v<SReplacementLease>);

    using Gen = EReplacementGeneration;
    constexpr SReplacementPreparationPolicy PreparePolicy{Trust, NativeEnvironment, Policy, Policy};
    constexpr SReplacementAdmission Admission{Trust, Policy};
    constexpr SRemovalPolicy Retain{Policy, {}};
    constexpr SRemovalPolicy Unload{Policy, Policy};

    // Fixture declarations are parsed without touching the native artifact.
    // The run script obtains digests from the actual independently built files.
    ExtensionMetadata Discovered(std::string_view id, std::string_view version,
                                 std::string_view digest, std::string_view abi = "1.0",
                                 std::string_view dependencies = "dependencies=0\n")
    {
        const auto text = std::string{"schema=2\nid="} + std::string{id} +
                          "\nversion=" + std::string{version} + "\nabi=" + std::string{abi} +
                          "\nsha256=" + std::string{digest} + "\n" + std::string{dependencies};
        return Take(DiscoverExtension(text));
    }

    ExtensionMetadata
    Versioned(std::string_view digest, SVersion version,
              std::string_view id = "demo.replacement.long_identity_for_allocations",
              std::span<const SDependencyDeclaration> dependencies = {})
    {
        constexpr std::array versions{ue::abi::AbiV1};
        return Take(ExtensionMetadata::Create(2, id, version, versions, digest, dependencies));
    }

    struct Fixture
    {
        Fixture(const std::filesystem::path& originalPath, std::string_view originalDigest,
                const std::filesystem::path& candidatePath, std::string_view candidateDigest)
            : OriginalPath(originalPath), CandidatePath(candidatePath),
              Original(Discovered("demo.replacement.long_identity_for_allocations", "1.0.0",
                                  originalDigest)),
              Candidate(Discovered("demo.replacement.long_identity_for_allocations", "2.0.0",
                                   candidateDigest))
        {
        }

        bool Start()
        {
            return Engine
                .Prepare(Gen::Original, Original, OriginalPath, Evidence(Original), Contracts.Views,
                         PreparePolicy)
                .has_value();
        }

        bool Stage()
        {
            return Engine
                .Prepare(Gen::Candidate, Candidate, CandidatePath, Evidence(Candidate),
                         Contracts.Views, PreparePolicy)
                .has_value();
        }

        std::expected<void, SReplacementFailure> Switch()
        {
            return Engine.Switch(Evidence(Original), Admission, Evidence(Candidate), Admission);
        }

        SReplacementLease Lease(bool protectedCall = false)
        {
            return Take(Engine.Acquire(protectedCall ? Protected : Scalar, {1, 0, 0},
                                       {protectedCall ? Contracts.Protected : Contracts.Pure}));
        }

        bool InvokeValue(const ContributionBinding& binding, const ExtensionMetadata& metadata,
                         std::uint64_t expected)
        {
            const std::uint64_t value = 41;
            return OutputIs(Engine.Invoke(binding, Inputs(Contracts, value), Evidence(metadata),
                                          Trust, Policy, InvokePolicy),
                            expected);
        }

        bool CurrentValue(std::uint64_t expected)
        {
            const auto lease = Lease();
            const auto binding =
                Take(ContributionBinding::Create(Contracts.Pure, *lease.Lease.View()));
            return InvokeValue(binding, lease.Generation == Gen::Original ? Original : Candidate,
                               expected);
        }

        void Stop(const ExtensionMetadata& metadata, Gen generation)
        {
            Check(Engine.WithdrawCurrent(Evidence(metadata), Trust, Policy));
            Check(Engine.Current() == Gen::None);
            Check(Engine.FinishInactive(generation, Evidence(metadata), Trust, Retain));
        }

        Definitions Contracts;
        std::filesystem::path OriginalPath;
        std::filesystem::path CandidatePath;
        ExtensionMetadata Original;
        ExtensionMetadata Candidate;
        ContributionId Scalar = Take(ContributionId::Parse("demo.scalar"));
        ContributionId Protected = Take(ContributionId::Parse("demo.protected"));
        NativeReplacement Engine;
    };

    bool Rejected(const std::expected<void, SReplacementFailure>& result, EReplacementPhase phase,
                  std::error_code error)
    {
        return !result && result.error().Phase == phase && result.error().Error == error;
    }

    template <typename T>
    bool RemovalRefused(const std::expected<T, SRemovalFailure>& result, ERemovalReason reason)
    {
        return !result && result.error().Reason == reason;
    }

    TResult<SPropertyAssessment> UnexpectedAssessment(const SContributionRegistration&,
                                                      const ContractDescriptor&,
                                                      const ContractProperty&)
    {
        std::abort();
    }

    struct CallbackGate
    {
        Fixture& Test;
        std::latch Entered{1};
        std::latch Proceed{1};
        bool NestedRefused = false;
    };

    struct CallbackTarget
    {
        CallbackGate* Gate;
    };

    TResult<void> CheckCallback(const CallbackTarget& target)
    {
        if (!target.Gate)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return {};
    }

    TResult<void> BlockingEffect(CallbackTarget& target, const std::uint64_t& input,
                                 std::uint64_t& response)
    {
        auto& gate = *target.Gate;
        gate.NestedRefused = Rejected(gate.Test.Switch(), EReplacementPhase::Admission,
                                      std::make_error_code(std::errc::device_or_resource_busy));
        gate.Entered.count_down();
        gate.Proceed.wait();
        response = input * 2;
        return {};
    }

    void TestSwitch(char** argv, const std::filesystem::path& marker)
    {
        Fixture test{argv[1], argv[2], argv[3], argv[4]};
        auto& engine = test.Engine;
        const auto initial = Marker(marker);
        Check(engine.Current() == Gen::None);
        Check(!engine.Acquire(test.Scalar, {1, 0, 0}, {test.Contracts.Pure}));
        Check(!test.Stage());
        Check(!test.Switch());
        Check(Marker(marker) == initial);
        Check(test.Start() && test.CurrentValue(42));
        Check(engine.Current() == Gen::Original);
        auto resolution = SResolutionRequirements{test.Contracts.Pure};
        resolution.AssessProperty = &UnexpectedAssessment;
        const auto untracked = engine.Acquire(test.Scalar, {1, 0, 0}, resolution);
        Check(!untracked &&
              untracked.error() == std::make_error_code(std::errc::operation_not_supported));
        Check(!engine.Acquire(test.Scalar, {9, 0, 0}, {test.Contracts.Pure}));
        Check(!engine.Acquire(test.Protected, {1, 0, 0}, {test.Contracts.Pure}));
        const auto before = Marker(marker);
        auto denied = PreparePolicy;
        denied.Trust = {};
        Check(!engine.Prepare(Gen::Candidate, test.Candidate, test.CandidatePath,
                              Evidence(test.Candidate), test.Contracts.Views, denied));
        denied = PreparePolicy;
        denied.Publication = {};
        Check(!engine.Prepare(Gen::Candidate, test.Candidate, test.CandidatePath,
                              Evidence(test.Candidate), test.Contracts.Views, denied));
        Check(!engine.Prepare(Gen::Candidate, test.Original, test.OriginalPath,
                              Evidence(test.Original), test.Contracts.Views, PreparePolicy));
        auto wrongId = Versioned(test.Candidate.DeclaredSha256(), {2, 0, 0}, "demo.other");
        Check(!engine.Prepare(Gen::Candidate, wrongId, test.CandidatePath, Evidence(wrongId),
                              test.Contracts.Views, PreparePolicy));
        auto sameDigest = Versioned(test.Original.DeclaredSha256(), {2, 0, 0});
        Check(!engine.Prepare(Gen::Candidate, sameDigest, test.OriginalPath, Evidence(sameDigest),
                              test.Contracts.Views, PreparePolicy));
        const std::array dependencies{SDependencyDeclaration{
            "demo.other", EDependencyKind::Optional, {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
        auto dependent = Versioned(test.Candidate.DeclaredSha256(), {2, 0, 0},
                                   test.Candidate.Id().Text(), dependencies);
        Check(!engine.Prepare(Gen::Candidate, dependent, test.CandidatePath, Evidence(dependent),
                              test.Contracts.Views, PreparePolicy));
        Check(Marker(marker) == before);
        Check(test.Stage());
        Check(Marker(marker) == before + "QDD" && engine.Current() == Gen::Original);
        Check(test.CurrentValue(42));
        Check(!test.Stage());
        Check(!engine.Switch(Evidence(test.Original), Admission, Evidence(test.Candidate), {}));
        Check(!engine.Switch(Evidence(test.Original), {}, Evidence(test.Candidate), Admission));
        Check(
            !engine.Switch(Evidence(test.Original), Admission, Evidence(test.Original), Admission));
        Check(engine.Current() == Gen::Original && test.CurrentValue(42));
        Check(RemovalRefused(
            engine.FinishInactive(Gen::Original, Evidence(test.Original), Trust, Retain),
            ERemovalReason::InvalidState));

        {
            auto originalLease = test.Lease();
            auto oldProtected = test.Lease(true);
            Check(originalLease.Generation == Gen::Original &&
                  oldProtected.Generation == Gen::Original);
            const auto originalView = *originalLease.Lease.View();
            const auto oldView = *oldProtected.Lease.View();
            const auto originalBinding =
                Take(ContributionBinding::Create(test.Contracts.Pure, originalView));
            const auto oldProtectedBinding =
                Take(ContributionBinding::Create(test.Contracts.Protected, oldView));
            CallbackGate gate{test};
            const auto properties = test.Contracts.ProtectedDeclarations.Properties();
            auto operation = Take(
                authority::ProtectedOperation::Create<CallbackTarget, std::uint64_t, std::uint64_t,
                                                      &CheckCallback, &BlockingEffect>(
                    std::cref(test.Contracts.ProtectedDeclarations), std::cref(properties[0]),
                    Value::Make<CallbackTarget>(CallbackTarget{&gate})));
            const std::array requirements{std::cref(properties[1])};
            const std::array mappings{authority::SEffectBinding{std::ref(operation), requirements}};
            const auto oldEffects = Take(authority::EffectBindings::Create(oldView, mappings));
            const auto grant = Take(
                authority::AuthorityGrant::Issue(std::cref(operation), std::cref(properties[1])));
            const std::array scope{std::cref(grant)};
            const std::uint64_t value = 41;
            const auto inputs = Inputs(test.Contracts, value);
            bool succeeded = false;
            const auto prior = Marker(marker);
            std::thread worker{
                [&]
                {
                    succeeded = OutputIs(
                        engine.InvokeProtected(oldProtectedBinding, inputs, Evidence(test.Original),
                                               Trust, Policy, oldEffects, scope, ProtectedPolicy),
                        83);
                }};
            gate.Entered.wait();
            const auto concurrent = test.Switch();
            const auto acquire = engine.Acquire(test.Scalar, {1, 0, 0}, {test.Contracts.Pure});
            const bool busy =
                Rejected(concurrent, EReplacementPhase::Admission,
                         std::make_error_code(std::errc::device_or_resource_busy)) &&
                !acquire &&
                acquire.error() == std::make_error_code(std::errc::device_or_resource_busy);
            gate.Proceed.count_down();
            worker.join();
            Check(busy && gate.NestedRefused && succeeded && Marker(marker) == prior + "I");
            Check(engine.Current() == Gen::Original);
            const auto cutover = Marker(marker);
            Check(test.Switch());
            Check(engine.Current() == Gen::Candidate && Marker(marker) == cutover);
            Check(!test.Switch());
            Check(RemovalRefused(
                engine.FinishInactive(Gen::Original, Evidence(test.Original), Trust, Unload),
                ERemovalReason::OutstandingLeases));
            Check(Refused(engine.Invoke(originalBinding, inputs, Evidence(test.Original), Trust,
                                        Policy, InvokePolicy)));
            Check(Refused(engine.Invoke(originalBinding, inputs, Evidence(test.Candidate), Trust,
                                        Policy, InvokePolicy)));
            Check(originalView.Descriptor().HasValue() && oldView.Descriptor().HasValue() &&
                  Marker(marker) == cutover);

            auto newLease = test.Lease();
            auto newProtected = test.Lease(true);
            Check(newLease.Generation == Gen::Candidate &&
                  newProtected.Generation == Gen::Candidate);
            const auto newView = *newProtected.Lease.View();
            Check(&newLease.Lease.View()->Descriptor() != &originalView.Descriptor());
            const auto binding =
                Take(ContributionBinding::Create(test.Contracts.Pure, *newLease.Lease.View()));
            const auto protectedBinding =
                Take(ContributionBinding::Create(test.Contracts.Protected, newView));
            Check(Refused(engine.Invoke(binding, inputs, Evidence(test.Original), Trust, Policy,
                                        InvokePolicy)));
            Check(Refused(engine.Invoke(binding, inputs, Evidence(test.Candidate), {}, Policy,
                                        InvokePolicy)));
            Check(Refused(
                engine.Invoke(binding, inputs, Evidence(test.Candidate), Trust, {}, InvokePolicy)));
            // A mapping associated with an old descriptor is not valid for the
            // new generation, even when its declarations are canonical.
            Check(
                Refused(engine.InvokeProtected(protectedBinding, inputs, Evidence(test.Candidate),
                                               Trust, Policy, oldEffects, scope, ProtectedPolicy)));
            std::size_t calls = 0;
            auto newOperation =
                Take(authority::ProtectedOperation::Create<Target, std::uint64_t, std::uint64_t,
                                                           &CheckTarget, &ExecuteEffect>(
                    std::cref(test.Contracts.ProtectedDeclarations), std::cref(properties[0]),
                    Value::Make<Target>(Target{&calls})));
            const std::array newMappings{
                authority::SEffectBinding{std::ref(newOperation), requirements}};
            const auto effects = Take(authority::EffectBindings::Create(newView, newMappings));
            Check(Refused(engine.InvokeProtected(protectedBinding, inputs, Evidence(test.Candidate),
                                                 Trust, Policy, effects, {}, ProtectedPolicy)));
            Check(Refused(engine.InvokeProtected(protectedBinding, inputs, Evidence(test.Candidate),
                                                 Trust, Policy, effects, scope, ProtectedPolicy)));
            Check(calls == 0 && Marker(marker) == cutover);
            const auto newGrant = Take(authority::AuthorityGrant::Issue(std::cref(newOperation),
                                                                        std::cref(properties[1])));
            const std::array newScope{std::cref(newGrant)};
            Check(
                OutputIs(engine.InvokeProtected(protectedBinding, inputs, Evidence(test.Candidate),
                                                Trust, Policy, effects, newScope, ProtectedPolicy),
                         84));
            Check(calls == 1 && test.InvokeValue(binding, test.Candidate, 43));
            Check(Marker(marker) == cutover + "II");
        }
        const auto beforeRelease = Marker(marker);
        const auto receipt =
            Take(engine.FinishInactive(Gen::Original, Evidence(test.Original), Trust, Unload));
        Check(receipt.InstanceReleased && receipt.Module == EModuleDisposition::ReferenceReleased);
        Check(Marker(marker) == beforeRelease + "LDR" && test.CurrentValue(43));
        Check(RemovalRefused(
            engine.FinishInactive(Gen::Original, Evidence(test.Original), Trust, Unload),
            ERemovalReason::InvalidState));
        test.Stop(test.Candidate, Gen::Candidate);
        Check(!engine.Acquire(test.Scalar, {1, 0, 0}, {test.Contracts.Pure}));
        Check(!test.Start() && !test.Switch());
    }

    void TestPreparation(char** argv, const std::filesystem::path& marker, int candidateIndex,
                         EReplacementPhase phase, bool cleanup)
    {
        Fixture test{argv[1], argv[2], argv[candidateIndex], argv[candidateIndex + 1]};
        Check(test.Start());
        const auto failed =
            test.Engine.Prepare(Gen::Candidate, test.Candidate, test.CandidatePath,
                                Evidence(test.Candidate), test.Contracts.Views, PreparePolicy);
        Check(!failed && failed.error().Phase == phase && test.Engine.Current() == Gen::Original);
        Check(!test.Switch() && test.CurrentValue(42));
        if (cleanup)
        {
            const auto prior = Marker(marker);
            Check(test.Engine.FinishInactive(Gen::Candidate, Evidence(test.Candidate), Trust,
                                             Retain));
            Check(Marker(marker) == prior + "LDR");
        }
        else
            Check(RemovalRefused(
                test.Engine.FinishInactive(Gen::Candidate, Evidence(test.Candidate), Trust, Retain),
                ERemovalReason::InvalidState));
        test.Stop(test.Original, Gen::Original);
    }

    void TestCompatibility(char** argv, int candidateIndex, bool alternateContracts = false)
    {
        Fixture test{argv[1], argv[2], argv[candidateIndex], argv[candidateIndex + 1]};
        Definitions alternate;
        Check(test.Start());
        Check(test.Engine.Prepare(
            Gen::Candidate, test.Candidate, test.CandidatePath, Evidence(test.Candidate),
            alternateContracts ? alternate.Views : test.Contracts.Views, PreparePolicy));
        const auto failed = test.Switch();
        Check(!failed && failed.error().Phase == EReplacementPhase::Compatibility);
        Check(test.Engine.Current() == Gen::Original && test.CurrentValue(42));
        Check(test.Engine.FinishInactive(Gen::Candidate, Evidence(test.Candidate), Trust, Retain));
        Check(!test.Switch());
        test.Stop(test.Original, Gen::Original);
    }

    void TestDigest(char** argv)
    {
        Fixture test{argv[1], argv[2], argv[3], argv[4]};
        Check(test.Start());
        const auto result =
            test.Engine.Prepare(Gen::Candidate, test.Candidate, test.OriginalPath,
                                Evidence(test.Candidate), test.Contracts.Views, PreparePolicy);
        Check(!result && result.error().Phase == EReplacementPhase::Preparation &&
              result.error().Load &&
              result.error().Load->Reason == ENativeLoadReason::DigestMismatch);
        Check(test.CurrentValue(42) && !test.Switch());
        test.Stop(test.Original, Gen::Original);
    }

    bool RefuseLoad(ENativeEnvironmentStage stage, const ExtensionMetadata&,
                    const std::filesystem::path&, void*) noexcept
    {
        return stage == ENativeEnvironmentStage::Prepare;
    }

    void TestLoadRefusal(char** argv, const std::filesystem::path& marker)
    {
        Fixture test{argv[1], argv[2], argv[3], argv[4]};
        Check(test.Start());
        const auto prior = Marker(marker);
        auto policy = PreparePolicy;
        policy.Environment = {&RefuseLoad, nullptr};
        const auto result =
            test.Engine.Prepare(Gen::Candidate, test.Candidate, test.CandidatePath,
                                Evidence(test.Candidate), test.Contracts.Views, policy);
        Check(!result && result.error().Phase == EReplacementPhase::Loading &&
              result.error().Load &&
              result.error().Load->Reason == ENativeLoadReason::EnvironmentRefused);
        Check(Marker(marker) == prior && test.CurrentValue(42) && !test.Switch());
        test.Stop(test.Original, Gen::Original);
    }

    void TestRetirementFailure(char** argv, const std::filesystem::path& marker)
    {
        Fixture test{argv[13], argv[14], argv[3], argv[4]};
        Check(test.Start() && test.Stage() && test.Switch());
        const auto prior = Marker(marker);
        const auto retired =
            test.Engine.FinishInactive(Gen::Original, Evidence(test.Original), Trust, Retain);
        Check(RemovalRefused(retired, ERemovalReason::InstanceReleaseFailed));
        Check(retired.error().Attempted && Marker(marker) == prior + "LDR");
        Check(RemovalRefused(
            test.Engine.FinishInactive(Gen::Original, Evidence(test.Original), Trust, Retain),
            ERemovalReason::InvalidState));
        Check(test.Engine.Current() == Gen::Candidate && test.CurrentValue(43));
        test.Stop(test.Candidate, Gen::Candidate);
    }

    // A real dependent plan is qualified separately from the autonomous
    // replacement profile. No graph migration or general replacement claim.
    void TestIntegratedDependencies(char** argv, const std::filesystem::path& marker)
    {
        const auto before = Marker(marker);
        const auto attempts = native::NativeRetention().Count.load();
        const auto prerequisite = Discovered("demo.prerequisite", "1.0.0", argv[2]);
        const auto dependent =
            Discovered("demo.dependent", "1.0.0", argv[4], "1.0",
                       "dependencies=1\ndep=required,demo.prerequisite,exact,1.0.0\n");
        const auto observedPrerequisite = Discovered("demo.prerequisite", "1.0.0", argv[2]);
        const auto observedDependent =
            Discovered("demo.dependent", "1.0.0", argv[4], "1.0",
                       "dependencies=1\ndep=required,demo.prerequisite,exact,1.0.0\n");
        const SHostEvidence firstEvidence{&observedPrerequisite, argv[2]};
        const SHostEvidence secondEvidence{&observedDependent, argv[4]};
        Check(prerequisite.Matches(observedPrerequisite) && dependent.Matches(observedDependent));
        Check(!DiscoverExtension("schema=2\nid=invalid\n"));
        const std::array missing{Assess(dependent)};
        Check(!DependencyPlan::Resolve(missing));
        const auto incompatible = Discovered("demo.prerequisite", "2.0.0", argv[2]);
        const std::array wrongVersion{Assess(incompatible), Assess(dependent)};
        Check(!DependencyPlan::Resolve(wrongVersion));
        const auto cyclic = Discovered("demo.prerequisite", "1.0.0", argv[2], "1.0",
                                       "dependencies=1\ndep=required,demo.dependent,exact,1.0.0\n");
        const std::array cycle{Assess(cyclic), Assess(dependent)};
        Check(!DependencyPlan::Resolve(cycle));
        const auto unsupported = Discovered("demo.unsupported", "1.0.0", argv[2], "99.0");
        const std::array unsupportedAssessments{Assess(unsupported)};
        const auto unsupportedCoordinatorOwner = std::make_unique<ActivationCoordinator>(
            Take(DependencyPlan::Resolve(unsupportedAssessments)));
        auto& unsupportedCoordinator = *unsupportedCoordinatorOwner;
        const auto unsupportedLoad = unsupportedCoordinator.PrepareNext(argv[1], NativeEnvironment);
        Check(!unsupportedLoad &&
              unsupportedLoad.error().Reason == ENativeLoadReason::UnsupportedAbi &&
              !unsupportedLoad.error().NativeCodeMayHaveRun());

        const std::array assessments{Assess(dependent), Assess(prerequisite)};
        auto plan = Take(DependencyPlan::Resolve(assessments));
        Check(plan.Order().size() == 2 && plan.Relations().size() == 1 &&
              plan.Candidates()[plan.Order()[0]].Id() == prerequisite.Id());
        const auto coordinatorOwner = std::make_unique<ActivationCoordinator>(std::move(plan));
        auto& coordinator = *coordinatorOwner;
        Check(!coordinator.PrepareNext(argv[1], {}));
        const auto mismatch = coordinator.PrepareNext(argv[3], NativeEnvironment);
        Check(!mismatch && mismatch.error().Reason == ENativeLoadReason::DigestMismatch &&
              !mismatch.error().NativeCodeMayHaveRun());
        auto refusedPreparation = Take(coordinator.PrepareNext(argv[1], NativeEnvironment));
        const auto denied = coordinator.LoadNext(std::move(refusedPreparation),
                                                 observedPrerequisite, {}, NativeEnvironment);
        Check(!denied && denied.error().Reason == ENativeLoadReason::TrustRefused &&
              !denied.error().NativeCodeMayHaveRun());
        Check(native::NativeRetention().Count.load() == attempts && Marker(marker) == before);

        const auto first =
            Take(coordinator.LoadNext(Take(coordinator.PrepareNext(argv[1], NativeEnvironment)),
                                      observedPrerequisite, Trust, NativeEnvironment));
        const auto second =
            Take(coordinator.LoadNext(Take(coordinator.PrepareNext(argv[3], NativeEnvironment)),
                                      observedDependent, Trust, NativeEnvironment));
        Check(native::NativeRetention().Count.load() == attempts + 2);
        Definitions definitions;
        NativePublication publication{coordinator};
        NativeLifetime lifetime{coordinator};
        Check(!publication.Publish(second, definitions.Views, secondEvidence, Trust, Policy));
        const auto early = coordinator.Activate(second, secondEvidence, Trust, Policy);
        Check(!early && early.error().Reason == EActivationReason::DependencyInactive &&
              !early.error().Attempted && publication.Count() == 0);
        Check(coordinator.Activate(first, firstEvidence, Trust, Policy));
        Check(coordinator.Activate(second, secondEvidence, Trust, Policy));
        Check(!publication.Publish(second, definitions.Views, secondEvidence, Trust, {}));
        Check(publication.Count() == 0 && Marker(marker) == before);
        Check(publication.Publish(second, definitions.Views, secondEvidence, Trust, Policy));
        Check(publication.Count() == 2 && Marker(marker) == before + "QDD");

        {
            const auto id = Take(ContributionId::Parse("demo.protected"));
            const auto lease = Take(publication.Acquire(id, {1, 0, 0}));
            const auto view = *lease.View();
            const auto binding = Take(ContributionBinding::Create(definitions.Protected, view));
            const auto properties = definitions.ProtectedDeclarations.Properties();
            std::size_t calls = 0;
            auto operation =
                Take(authority::ProtectedOperation::Create<Target, std::uint64_t, std::uint64_t,
                                                           &CheckTarget, &ExecuteEffect>(
                    std::cref(definitions.ProtectedDeclarations), std::cref(properties[0]),
                    Value::Make<Target>(Target{&calls})));
            const std::array requirements{std::cref(properties[1])};
            const std::array mappings{authority::SEffectBinding{std::ref(operation), requirements}};
            const auto effects = Take(authority::EffectBindings::Create(view, mappings));
            const auto grant = Take(
                authority::AuthorityGrant::Issue(std::cref(operation), std::cref(properties[1])));
            const std::array scope{std::cref(grant)};
            const std::uint64_t value = 41;
            const auto inputs = Inputs(definitions, value);
            Check(Refused(publication.InvokeProtected(binding, inputs, secondEvidence, Trust,
                                                      Policy, effects, {}, ProtectedPolicy)));
            Check(Refused(publication.InvokeProtected(binding, inputs, firstEvidence, Trust, Policy,
                                                      effects, scope, ProtectedPolicy)));
            Check(calls == 0 && Marker(marker) == before + "QDD");
            Check(OutputIs(publication.InvokeProtected(binding, inputs, secondEvidence, Trust,
                                                       Policy, effects, scope, ProtectedPolicy),
                           84));
            Check(calls == 1 && Marker(marker) == before + "QDDI");
            Check(RemovalRefused(lifetime.Quiesce(first, firstEvidence, Trust, Policy),
                                 ERemovalReason::DependentPresent));
            Check(lifetime.Quiesce(second, secondEvidence, Trust, Policy));
            Check(publication.Count() == 0);
            Check(Refused(publication.InvokeProtected(binding, inputs, secondEvidence, Trust,
                                                      Policy, effects, scope, ProtectedPolicy)));
            Check(RemovalRefused(lifetime.Finish(second, secondEvidence, Trust, Retain),
                                 ERemovalReason::OutstandingLeases));
            Check(calls == 1 && Marker(marker) == before + "QDDI");
        }
        Check(lifetime.Finish(second, secondEvidence, Trust, Retain));
        Check(lifetime.Quiesce(first, firstEvidence, Trust, Policy));
        Check(lifetime.Finish(first, firstEvidence, Trust, Retain));
        Check(coordinator.State(first) == EActivationState::Retired &&
              coordinator.State(second) == EActivationState::Retired &&
              Marker(marker) == before + "QDDILDRLDR");
        std::cout << "M05 integrated discovery/dependency/invocation/removal: OK\n";
    }

    [[maybe_unused]] void Tests(char** argv, const std::filesystem::path& marker)
    {
        TestSwitch(argv, marker);
        TestIntegratedDependencies(argv, marker);
        TestCompatibility(argv, 5);
        TestCompatibility(argv, 7);
        TestCompatibility(argv, 3, true);
        TestPreparation(argv, marker, 9, EReplacementPhase::Activation, false);
        TestPreparation(argv, marker, 11, EReplacementPhase::Publication, true);
        TestDigest(argv);
        TestLoadRefusal(argv, marker);
        TestRetirementFailure(argv, marker);
    }

#if defined(UE_NATIVE_REPLACEMENT_BENCHMARK) || defined(UE_NATIVE_REPLACEMENT_ALLOCATION_BENCHMARK)
    DependencyPlan Plan(const ExtensionMetadata& metadata)
    {
        const std::array assessments{Assess(metadata)};
        return Take(DependencyPlan::Resolve(assessments));
    }

    struct ReferenceContext
    {
        ReferenceContext(const ExtensionMetadata& metadata, const std::filesystem::path& path,
                         const Definitions& definitions)
            : Coordinator(Plan(metadata)), Index(Load(Coordinator, path, metadata)),
              Publication(Coordinator), Lifetime(Coordinator)
        {
            Check(Coordinator.Activate(Index, Evidence(metadata), Trust, Policy));
            Check(Publication.Publish(Index, definitions.Views, Evidence(metadata), Trust, Policy));
        }
        ActivationCoordinator Coordinator;
        std::size_t Index;
        NativePublication Publication;
        NativeLifetime Lifetime;
    };

    // Independent known-fixture orchestration with the same M03 compatibility,
    // lifetime transaction and new admission checks. No generic facade.
    struct Reference
    {
        explicit Reference(Fixture& test)
            : Test(test), Original(test.Original, test.OriginalPath, test.Contracts),
              Candidate(test.Candidate, test.CandidatePath, test.Contracts), Current(&Original)
        {
        }

        bool Switch()
        {
            if (Current != &Original || !Assess(Test.Candidate).IsApproved() ||
                !Policy.Authorize(Test.Candidate, Policy.Context))
                return false;
            // Both are local private catalogs; raw views are valid throughout
            // this fixed operation. Both benchmark paths retain OS references.
            const auto oldEntries = Original.Publication.Entries();
            const auto newEntries = Candidate.Publication.Entries();
            if (oldEntries.size() != newEntries.size() || oldEntries.empty())
                return false;
            for (const auto& entry : oldEntries)
            {
                const auto oldContract = entry.Contribution.Contract();
                if (!oldContract)
                    return false;
                const auto& descriptor = entry.Contribution.Descriptor();
                const auto match = ResolveExplicit(newEntries, descriptor.Id(),
                                                   descriptor.Version(), {*oldContract});
                if (!match || descriptor.Kind() != match->Contribution.Descriptor().Kind())
                    return false;
            }
            if (!Original.Lifetime.Quiesce(Original.Index, Evidence(Test.Original), Trust, Policy))
                return false;
            Current = &Candidate;
            return true;
        }

        void Finish()
        {
            Check(Current == &Candidate);
            const auto lease = Take(Current->Publication.Acquire(Test.Scalar, {1, 0, 0}));
            const auto binding =
                Take(ContributionBinding::Create(Test.Contracts.Pure, *lease.View()));
            const std::uint64_t value = 41;
            Check(OutputIs(Current->Publication.Invoke(binding, Inputs(Test.Contracts, value),
                                                       Evidence(Test.Candidate), Trust, Policy,
                                                       InvokePolicy),
                           43));
        }

        void Cleanup()
        {
            Check(Original.Lifetime.Finish(Original.Index, Evidence(Test.Original), Trust, Retain));
            Check(Candidate.Lifetime.Quiesce(Candidate.Index, Evidence(Test.Candidate), Trust,
                                             Policy));
            Check(Candidate.Lifetime.Finish(Candidate.Index, Evidence(Test.Candidate), Trust,
                                            Retain));
        }
        Fixture& Test;
        ReferenceContext Original;
        ReferenceContext Candidate;
        ReferenceContext* Current;
    };

    struct Measurements
    {
        std::array<double, 7> Time{};
        std::uint64_t Allocations = 0;
        std::uint64_t Bytes = 0;
        std::uint64_t Releases = 0;
    };

    template <typename Operation>
    void Measure(const Operation& operation, Measurements& result, std::size_t sample)
    {
#if defined(UE_NATIVE_REPLACEMENT_ALLOCATION_BENCHMARK)
        (void)sample;
        ue::benchmarks::SAllocationStats stats{};
        bool success = false;
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            success = operation();
        }
        Check(success);
        result.Allocations += stats.Allocations;
        result.Bytes += stats.RequestedBytes;
        result.Releases += stats.Deallocations;
#else
        const auto start = std::chrono::steady_clock::now();
        const bool success = operation();
        const auto end = std::chrono::steady_clock::now();
        Check(success);
        result.Time[sample] = std::chrono::duration<double, std::micro>(end - start).count();
#endif
    }

    void Report(std::string_view name, Measurements& result)
    {
#if defined(UE_NATIVE_REPLACEMENT_ALLOCATION_BENCHMARK)
        std::cout << name << ": 7 operations, C++ allocations " << result.Allocations << ", bytes "
                  << result.Bytes << ", releases " << result.Releases << '\n';
#else
        std::ranges::sort(result.Time);
        std::cout << name << " min/median/max (us): " << result.Time.front() << '/'
                  << result.Time[3] << '/' << result.Time.back() << '\n';
#endif
    }

    void Benchmark(char** argv, const std::filesystem::path& marker)
    {
        Measurements reference{}, engine{};
        for (std::size_t sample = 0; sample < reference.Time.size(); ++sample)
        {
            Fixture test{argv[1], argv[2], argv[3], argv[4]};
            Reference ref{test};
            Check(test.Start() && test.Stage());
            const auto prior = Marker(marker);
            const auto referenceOperation = [&] { return ref.Switch(); };
            const auto engineOperation = [&] { return test.Switch().has_value(); };
            if (sample % 2 == 0)
            {
                Measure(referenceOperation, reference, sample);
                Measure(engineOperation, engine, sample);
            }
            else
            {
                Measure(engineOperation, engine, sample);
                Measure(referenceOperation, reference, sample);
            }
            Check(Marker(marker) == prior);
            ref.Finish();
            Check(test.Engine.Current() == Gen::Candidate && test.CurrentValue(43));
            ref.Cleanup();
            Check(
                test.Engine.FinishInactive(Gen::Original, Evidence(test.Original), Trust, Retain));
            test.Stop(test.Candidate, Gen::Candidate);
        }
        Report("Reference replacement", reference);
        Report("Universal Engine replacement", engine);
#if defined(UE_NATIVE_REPLACEMENT_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope tracking{control};
            void* allocation = ::operator new(1);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.Deallocations == 1);
        Fixture baseline{argv[1], argv[2], argv[3], argv[4]};
        Check(baseline.Start() && baseline.Stage());
        ue::benchmarks::SAllocationStats baselineStats{};
        {
            const ue::benchmarks::AllocationScope tracking{baselineStats};
            Check(baseline.Switch());
        }
        Check(baselineStats.Attempts > 0);
        Check(baseline.Engine.FinishInactive(Gen::Original, Evidence(baseline.Original), Trust,
                                             Retain));
        baseline.Stop(baseline.Candidate, Gen::Candidate);
        for (std::uint64_t attempt = 1; attempt <= baselineStats.Attempts; ++attempt)
        {
            Fixture test{argv[1], argv[2], argv[3], argv[4]};
            Check(test.Start() && test.Stage());
            const auto prior = Marker(marker);
            ue::benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = attempt;
            {
                const ue::benchmarks::AllocationScope tracking{stats};
                const auto failure = test.Switch();
                Check(!failure);
                Check(failure.error().Error == std::make_error_code(std::errc::not_enough_memory) ||
                      (failure.error().Removal &&
                       failure.error().Removal->Reason == ERemovalReason::ResourceExhausted));
            }
            Check(stats.Attempts == attempt && test.Engine.Current() == Gen::Original &&
                  Marker(marker) == prior);
            Check(test.CurrentValue(42) && test.Switch() && test.CurrentValue(43));
            Check(
                test.Engine.FinishInactive(Gen::Original, Evidence(test.Original), Trust, Retain));
            test.Stop(test.Candidate, Gen::Candidate);
        }
        std::cout << "Injected replacement allocation failures: " << baselineStats.Attempts << '/'
                  << baselineStats.Attempts << '\n';
#endif
    }
#endif
} // namespace

int main(int argc, char** argv)
{
    if (argc != 16)
        return 1;
    const std::filesystem::path marker{argv[15]};
#if defined(UE_NATIVE_REPLACEMENT_BENCHMARK) || defined(UE_NATIVE_REPLACEMENT_ALLOCATION_BENCHMARK)
    Benchmark(argv, marker);
#else
    Tests(argv, marker);
#endif
    std::cout << "Native replacement: OK\n";
    return 0;
}
