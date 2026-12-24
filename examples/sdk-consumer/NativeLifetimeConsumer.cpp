#include "NativePublicationFixture.hpp"

#include <ue/extension/NativeLifetime.hpp>

#include <memory>
#include <optional>
#include <vector>

#if defined(UE_NATIVE_LIFETIME_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#elif defined(UE_NATIVE_LIFETIME_BENCHMARK)
#include <chrono>
#endif

namespace
{
    static_assert(!std::is_copy_constructible_v<ContributionLease>);
    static_assert(std::is_nothrow_move_constructible_v<ContributionLease>);
    static_assert(!std::is_move_assignable_v<ContributionLease>);
    static_assert(!std::is_move_constructible_v<NativeLifetime>);
    static_assert(offsetof(ue_lifetime_descriptor, flags) == 12);

    constexpr SRemovalPolicy Retain{Policy, {}};
    constexpr SRemovalPolicy Unload{Policy, Policy};

    DependencyPlan Plan(const ExtensionMetadata& metadata)
    {
        const std::array assessments{Assess(metadata)};
        return Take(DependencyPlan::Resolve(assessments));
    }

    struct Session
    {
        Session(const std::filesystem::path& path, std::string_view digest,
                const Definitions& definitions, bool activate = true)
            : MetadataValue(
                  Metadata("demo.lifetime.fixture.long_identity_for_allocations", digest)),
              Coordinator(Plan(MetadataValue)), Index(Load(Coordinator, path, MetadataValue)),
              Publication(Coordinator), Lifetime(Coordinator)
        {
            if (activate)
            {
                Check(Coordinator.Activate(Index, Evidence(MetadataValue), Trust, Policy));
                Check(Publication.Publish(Index, definitions.Views, Evidence(MetadataValue), Trust,
                                          Policy));
            }
        }

        ExtensionMetadata MetadataValue;
        ActivationCoordinator Coordinator;
        const std::size_t Index;
        NativePublication Publication;
        NativeLifetime Lifetime;
    };

    template <typename T>
    bool RefusedRemoval(const std::expected<T, SRemovalFailure>& result, ERemovalReason reason,
                        bool attempted = false)
    {
        return !result && result.error().Reason == reason && result.error().Attempted == attempted;
    }

    struct EffectGate
    {
        NativeLifetime& Lifetime;
        std::size_t Index;
        SHostEvidence Observation;
        std::latch Entered{1};
        std::latch Proceed{1};
        bool NestedRefused = false;
    };

    struct CallbackTarget
    {
        EffectGate* Gate;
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
        gate.NestedRefused =
            RefusedRemoval(gate.Lifetime.Quiesce(gate.Index, gate.Observation, Trust, Policy),
                           ERemovalReason::Busy);
        gate.Entered.count_down();
        gate.Proceed.wait();
        response = input * 2;
        return {};
    }

    void TestTracked(const std::filesystem::path& path, std::string_view digest,
                     const std::filesystem::path& marker)
    {
        Definitions definitions;
        const auto sessionOwner = std::make_unique<Session>(path, digest, definitions);
        auto& session = *sessionOwner;
        auto& publication = session.Publication;
        auto& lifetime = session.Lifetime;
        const auto observation = Evidence(session.MetadataValue);
        const auto index = session.Index;
        NativePublication second{session.Coordinator};
        Check(second.Publish(index, definitions.Views, observation, Trust, Policy));
        const auto scalar = Take(ContributionId::Parse("demo.scalar"));
        const auto protectedId = Take(ContributionId::Parse("demo.protected"));
        const auto before = Marker(marker);
        Check(RefusedRemoval(lifetime.Finish(index, observation, Trust, Unload),
                             ERemovalReason::InvalidState));
        Check(RefusedRemoval(lifetime.Quiesce(index, observation, Trust, {}),
                             ERemovalReason::TrustOrAuthorityRefused));
        Check(RefusedRemoval(lifetime.Quiesce(index, observation, {}, Policy),
                             ERemovalReason::TrustOrAuthorityRefused));
        Check(Marker(marker) == before && publication.Count() == 2 && second.Count() == 2);

        // A lease keeps descriptor storage valid even after its publisher dies.
        auto transient = std::make_unique<NativePublication>(session.Coordinator);
        Check(transient->Publish(index, definitions.Views, observation, Trust, Policy));
        std::optional<ContributionLease> orphan{Take(transient->Acquire(scalar, {1, 0, 0}))};
        const auto* orphanDescriptor = &orphan->View()->Descriptor();
        transient.reset();
        Check(orphan->View()->Descriptor().Id() == scalar &&
              &orphan->View()->Descriptor() == orphanDescriptor);

        {
            auto original = Take(publication.Acquire(protectedId, {1, 0, 0}));
            auto lease = std::move(original);
            Check(!original.View() && lease.View());
            auto secondLease = Take(second.Acquire(scalar, {1, 0, 0}));
            const auto view = *lease.View();
            const auto binding = Take(ContributionBinding::Create(definitions.Protected, view));
            const auto secondBinding =
                Take(ContributionBinding::Create(definitions.Pure, *secondLease.View()));

            // Check the actual invocation-scoped C effect callback, not just
            // a host policy before producer execution.
            EffectGate gate{lifetime, index, observation};
            const auto properties = definitions.ProtectedDeclarations.Properties();
            auto operation = Take(
                authority::ProtectedOperation::Create<CallbackTarget, std::uint64_t, std::uint64_t,
                                                      &CheckCallback, &BlockingEffect>(
                    std::cref(definitions.ProtectedDeclarations), std::cref(properties[0]),
                    Value::Make<CallbackTarget>(CallbackTarget{&gate})));
            const std::array requirements{std::cref(properties[1])};
            const std::array mappings{authority::SEffectBinding{std::ref(operation), requirements}};
            const auto effects = Take(authority::EffectBindings::Create(view, mappings));
            const auto grant = Take(
                authority::AuthorityGrant::Issue(std::cref(operation), std::cref(properties[1])));
            const std::array scope{std::cref(grant)};
            const std::uint64_t value = 41;
            const auto inputs = Inputs(definitions, value);
            bool succeeded = false;
            const auto prior = Marker(marker);
            std::thread worker{
                [&]
                {
                    succeeded = OutputIs(publication.InvokeProtected(binding, inputs, observation,
                                                                     Trust, Policy, effects, scope,
                                                                     ProtectedPolicy),
                                         83);
                }};
            gate.Entered.wait();
            const auto concurrent = lifetime.Quiesce(index, observation, Trust, Policy);
            const auto concurrentFinish = lifetime.Finish(index, observation, Trust, Unload);
            const bool busy = RefusedRemoval(concurrent, ERemovalReason::Busy) &&
                              RefusedRemoval(concurrentFinish, ERemovalReason::Busy);
            gate.Proceed.count_down();
            worker.join();
            Check(busy && gate.NestedRefused && succeeded && Marker(marker) == prior + "I");
            Check(session.Coordinator.State(index) == EActivationState::Active);

            Check(lifetime.Quiesce(index, observation, Trust, Policy));
            Check(session.Coordinator.State(index) == EActivationState::Quiescing);
            Check(publication.Count() == 0 && second.Count() == 0);
            Check(!publication.Acquire(protectedId, {1, 0, 0}));
            Check(!second.Acquire(scalar, {1, 0, 0}));
            Check(!publication.Publish(index, definitions.Views, observation, Trust, Policy));
            Check(Refused(publication.InvokeProtected(binding, inputs, observation, Trust, Policy,
                                                      effects, scope, ProtectedPolicy)));
            Check(Refused(
                second.Invoke(secondBinding, inputs, observation, Trust, Policy, InvokePolicy)));
            Check(RefusedRemoval(lifetime.Finish(index, observation, Trust, Unload),
                                 ERemovalReason::OutstandingLeases));
            Check(lease.View()->Descriptor().Id() == protectedId &&
                  secondLease.View()->Descriptor().Id() == scalar);
            Check(Marker(marker) == prior + "I");
        }
        Check(RefusedRemoval(lifetime.Finish(index, observation, Trust, Unload),
                             ERemovalReason::OutstandingLeases));
        Check(orphan->View()->Descriptor().HasValue());
        orphan.reset();
        Check(RefusedRemoval(lifetime.Finish(index, observation, {}, Unload),
                             ERemovalReason::TrustOrAuthorityRefused));

        const auto prior = Marker(marker);
        // This is the first load of this controlled fixture in the process.
        // It has no escaped native callbacks/threads/aliases or other users.
        const auto receipt = Take(lifetime.Finish(index, observation, Trust, Unload));
        Check(receipt.InstanceReleased && receipt.Module == EModuleDisposition::ReferenceReleased);
        Check(session.Coordinator.State(index) == EActivationState::Retired);
        Check(Marker(marker) == prior + "LDR");
        Check(RefusedRemoval(lifetime.Finish(index, observation, Trust, Unload),
                             ERemovalReason::InvalidState));
        Check(!session.Coordinator.Activate(index, observation, Trust, Policy));
        Check(!session.Coordinator.PrepareNext(path, NativeEnvironment));
        Check(Marker(marker) == prior + "LDR");
    }

    void TestLegacyBorrow(const std::filesystem::path& path, std::string_view digest,
                          const std::filesystem::path& marker)
    {
        Definitions definitions;
        const auto sessionOwner = std::make_unique<Session>(path, digest, definitions);
        auto& session = *sessionOwner;
        const auto observation = Evidence(session.MetadataValue);
        // A copied old M03 view keeps the existing owner-lifetime contract.
        const auto registrations = Take(session.Publication.Discover());
        Check(registrations.size() == 2);
        const auto view = registrations.front().Contribution;
        const auto binding = Take(ContributionBinding::Create(definitions.Pure, view));
        const std::uint64_t value = 41;
        const auto inputs = Inputs(definitions, value);
        const auto prior = Marker(marker);
        Check(session.Lifetime.Quiesce(session.Index, observation, Trust, Policy));
        Check(session.Publication.Count() == 0 && view.Descriptor().HasValue());
        const auto result =
            Take(session.Lifetime.Finish(session.Index, observation, Trust, Unload));
        Check(result.InstanceReleased &&
              result.Module == EModuleDisposition::RetainedUntrackedBorrow);
        Check(view.Descriptor().HasValue() &&
              Refused(session.Publication.Invoke(binding, inputs, observation, Trust, Policy,
                                                 InvokePolicy)));
        Check(Marker(marker) == prior + "LDR");
    }

    void TestLeaseLimit(const std::filesystem::path& path, std::string_view digest)
    {
        Definitions definitions;
        const auto sessionOwner = std::make_unique<Session>(path, digest, definitions);
        auto& session = *sessionOwner;
        const auto scalar = Take(ContributionId::Parse("demo.scalar"));
        std::vector<ContributionLease> leases;
        leases.reserve(MaxNativeContributionLeases);
        for (std::size_t i = 0; i < MaxNativeContributionLeases; ++i)
            leases.push_back(Take(session.Publication.Acquire(scalar, {1, 0, 0})));
        const auto excess = session.Publication.Acquire(scalar, {1, 0, 0});
        Check(!excess && excess.error() == std::make_error_code(std::errc::no_buffer_space));
        leases.pop_back();
        leases.push_back(Take(session.Publication.Acquire(scalar, {1, 0, 0})));
        const auto observation = Evidence(session.MetadataValue);
        Check(session.Lifetime.Quiesce(session.Index, observation, Trust, Policy));
        Check(RefusedRemoval(session.Lifetime.Finish(session.Index, observation, Trust, Retain),
                             ERemovalReason::OutstandingLeases));
        leases.clear();
        const auto receipt =
            Take(session.Lifetime.Finish(session.Index, observation, Trust, Retain));
        Check(receipt.InstanceReleased && receipt.Module == EModuleDisposition::RetainedHostPolicy);
    }

    void TestRetained(const std::filesystem::path& path, std::string_view digest,
                      const std::filesystem::path& marker, EModuleDisposition expected, bool active,
                      SRemovalPolicy policy)
    {
        Definitions definitions;
        const auto sessionOwner = std::make_unique<Session>(path, digest, definitions, active);
        auto& session = *sessionOwner;
        const auto observation = Evidence(session.MetadataValue);
        const auto prior = Marker(marker);
        Check(session.Lifetime.Quiesce(session.Index, observation, Trust, Policy));
        const auto receipt =
            Take(session.Lifetime.Finish(session.Index, observation, Trust, policy));
        Check(receipt.InstanceReleased == active && receipt.Module == expected);
        Check(session.Coordinator.State(session.Index) == EActivationState::Retired);
        Check(Marker(marker) == prior + (active ? "LDR" : ""));
    }

    void TestFailed(const std::filesystem::path& path, std::string_view digest,
                    const std::filesystem::path& marker, ERemovalPhase phase, ERemovalReason reason,
                    ue_abi_status status, std::string_view events)
    {
        Definitions definitions;
        const auto sessionOwner = std::make_unique<Session>(path, digest, definitions);
        auto& session = *sessionOwner;
        const auto observation = Evidence(session.MetadataValue);
        Check(session.Lifetime.Quiesce(session.Index, observation, Trust, Policy));
        const auto prior = Marker(marker);
        const auto failed = session.Lifetime.Finish(session.Index, observation, Trust, Unload);
        Check(RefusedRemoval(failed, reason, true) && failed.error().Phase == phase &&
              failed.error().Status == status && !failed.error().InstanceReleased);
        Check(session.Publication.Count() == 0 &&
              session.Coordinator.State(session.Index) == EActivationState::RemovalFailed);
        Check(RefusedRemoval(session.Lifetime.Finish(session.Index, observation, Trust, Unload),
                             ERemovalReason::InvalidState));
        Check(RefusedRemoval(session.Lifetime.Quiesce(session.Index, observation, Trust, Policy),
                             ERemovalReason::InvalidState));
        Check(Marker(marker) == prior + std::string{events});
    }

    void TestDependencies(const std::filesystem::path& path, std::string_view digest,
                          const std::filesystem::path& dependentPath,
                          std::string_view dependentDigest, EDependencyKind kind)
    {
        auto dependency = Metadata("demo.dependency", digest);
        const std::array dependencies{SDependencyDeclaration{
            "demo.dependency", kind, {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
        auto dependent = Metadata("demo.dependent", dependentDigest, dependencies);
        const std::array assessments{Assess(dependency), Assess(dependent)};
        const auto coordinatorOwner =
            std::make_unique<ActivationCoordinator>(Take(DependencyPlan::Resolve(assessments)));
        auto& coordinator = *coordinatorOwner;
        const auto a = Load(coordinator, path, dependency);
        const auto b = Load(coordinator, dependentPath, dependent);
        Check(coordinator.Activate(a, Evidence(dependency), Trust, Policy));
        Check(coordinator.Activate(b, Evidence(dependent), Trust, Policy));
        NativeLifetime lifetime{coordinator};
        Check(RefusedRemoval(lifetime.Quiesce(a, Evidence(dependency), Trust, Policy),
                             ERemovalReason::DependentPresent));
        Check(lifetime.Quiesce(b, Evidence(dependent), Trust, Policy));
        Check(RefusedRemoval(lifetime.Quiesce(a, Evidence(dependency), Trust, Policy),
                             ERemovalReason::DependentPresent));
        Check(lifetime.Finish(b, Evidence(dependent), Trust, Retain));
        Check(lifetime.Quiesce(a, Evidence(dependency), Trust, Policy));
        Check(lifetime.Finish(a, Evidence(dependency), Trust, Retain));
    }

    [[maybe_unused]] void Tests(char** argv, const std::filesystem::path& marker)
    {
        TestTracked(argv[1], argv[2], marker);
        TestLegacyBorrow(argv[1], argv[2], marker);
        TestLeaseLimit(argv[1], argv[2]);
        TestRetained(argv[1], argv[2], marker, EModuleDisposition::RetainedLoadOnly, false, Unload);
        TestRetained(argv[1], argv[2], marker, EModuleDisposition::RetainedHostPolicy, true,
                     Retain);
        TestRetained(argv[15], argv[16], marker, EModuleDisposition::RetainedProducerPolicy, true,
                     Unload);
        TestFailed(argv[3], argv[4], marker, ERemovalPhase::Negotiation,
                   ERemovalReason::InterfaceUnavailable, UE_ABI_OK, "");
        TestFailed(argv[5], argv[6], marker, ERemovalPhase::Negotiation,
                   ERemovalReason::InvalidInterface, UE_ABI_OK, "L");
        TestFailed(argv[7], argv[8], marker, ERemovalPhase::Negotiation,
                   ERemovalReason::InvalidInterface, UE_ABI_OK, "L");
        TestFailed(argv[9], argv[10], marker, ERemovalPhase::Negotiation,
                   ERemovalReason::InvalidInterface, 999, "L");
        TestFailed(argv[11], argv[12], marker, ERemovalPhase::Deactivation,
                   ERemovalReason::DeactivationFailed, UE_ABI_INTERNAL_ERROR, "LD");
        TestFailed(argv[13], argv[14], marker, ERemovalPhase::InstanceRelease,
                   ERemovalReason::InstanceReleaseFailed, UE_ABI_INTERNAL_ERROR, "LDR");
        TestDependencies(argv[1], argv[2], argv[15], argv[16], EDependencyKind::Required);
        TestDependencies(argv[1], argv[2], argv[15], argv[16], EDependencyKind::Optional);
    }

#if defined(UE_NATIVE_LIFETIME_BENCHMARK) || defined(UE_NATIVE_LIFETIME_ALLOCATION_BENCHMARK)
    native::SRetainedNativeAttempt* LoadReference(const std::filesystem::path& path,
                                                  const ExtensionMetadata& metadata)
    {
        Check(Assess(metadata).IsApproved());
        auto file = Take(native::NativeFile::Prepare(path));
        Check(file.Digest() == metadata.DeclaredSha256() && file.Check());
        auto* slot = native::NativeRetention().Reserve(file.Size());
        Check(slot);
        slot->Module = Take(file.Load());
        auto query = Take(file.Query(slot->Module));
        slot->File = file.Release();
        Check(ue::abi::NegotiateAbi(query, metadata.AbiVersions()));
        const auto activationQuery = native::ActivationSymbol<ue_activation_query_fn>(
            slot->Module, "ue_extension_activation_query");
        const auto initialize = native::ActivationSymbol<ue_activation_initialize_fn>(
            slot->Module, "ue_extension_activation_initialize");
        Check(activationQuery && initialize);
        ue_activation_descriptor descriptor{};
        Check(activationQuery(UE_ACTIVATION_ABI_MAJOR, UE_ACTIVATION_ABI_MINOR,
                              UE_ACTIVATION_DESCRIPTOR_V1_SIZE, &descriptor) == UE_ABI_OK);
        Check(descriptor.struct_size == UE_ACTIVATION_DESCRIPTOR_V1_SIZE &&
              descriptor.abi_major == UE_ACTIVATION_ABI_MAJOR &&
              descriptor.abi_minor == UE_ACTIVATION_ABI_MINOR);
        Check(initialize(&slot->Instance) == UE_ABI_OK && slot->Instance);
        return slot;
    }

    // Fixed two-entry known-fixture reference with the same canonical catalog,
    // trust checks, native query and producer release. No general registry.
    struct Reference
    {
        Reference(const std::filesystem::path& path, std::string_view digest,
                  const Definitions& definitions)
            : MetadataValue(
                  Metadata("demo.lifetime.fixture.long_identity_for_allocations", digest)),
              Retained(LoadReference(path, MetadataValue))
        {
            const auto query = native::ActivationSymbol<ue_contribution_query_fn>(
                Retained->Module, "ue_extension_contribution_query");
            const auto describe = native::ActivationSymbol<ue_contribution_describe_fn>(
                Retained->Module, "ue_extension_contribution_describe");
            Check(query && describe);
            ue_contribution_query_result result{};
            Check(query(Retained->Instance, UE_CONTRIBUTION_ABI_MAJOR, UE_CONTRIBUTION_ABI_MINOR,
                        UE_CONTRIBUTION_QUERY_V1_SIZE, &result) == UE_ABI_OK &&
                  result.count == 2 && result.struct_size == UE_CONTRIBUTION_QUERY_V1_SIZE &&
                  result.abi_major == UE_CONTRIBUTION_ABI_MAJOR &&
                  result.abi_minor == UE_CONTRIBUTION_ABI_MINOR);
            for (std::uint32_t i = 0; i < result.count; ++i)
            {
                ue_contribution_description description{};
                Check(describe(Retained->Instance, i, UE_CONTRIBUTION_DESCRIPTION_V1_SIZE,
                               &description) == UE_ABI_OK &&
                      description.struct_size == UE_CONTRIBUTION_DESCRIPTION_V1_SIZE);
                const std::string_view id = i == 0 ? "demo.scalar" : "demo.protected";
                Check(std::string_view{description.id} == id &&
                      std::string_view{description.kind} == "demo.operation");
                const auto view = definitions.Views[i];
                auto descriptor = Take(ContributionDescriptor::Create(
                    Take(ContributionId::Parse(id)), {1, 0, 0},
                    Take(ContributionKindId::Parse("demo.operation")), MetadataValue.Id()));
                Owned[i] = std::make_shared<ContributionDescriptor>(std::move(descriptor));
                Check(Catalog->Register(Take(ContributionView::Create(std::cref(*Owned[i]), view)),
                                        EContributionAvailability::Available));
            }
        }

        bool Remove()
        {
            if (!Assess(MetadataValue).IsApproved() ||
                !Policy.Authorize(MetadataValue, Policy.Context))
                return false;
            auto empty = std::make_unique<ContributionCatalog>();
            Catalog.swap(empty);
            if (!Assess(MetadataValue).IsApproved() ||
                !Policy.Authorize(MetadataValue, Policy.Context))
                return false;
            const auto query = native::ActivationSymbol<ue_lifetime_query_fn>(
                Retained->Module, "ue_extension_lifetime_query");
            const auto deactivate = native::ActivationSymbol<ue_lifetime_deactivate_fn>(
                Retained->Module, "ue_extension_lifetime_deactivate");
            const auto release = native::ActivationSymbol<ue_lifetime_release_fn>(
                Retained->Module, "ue_extension_lifetime_release");
            ue_lifetime_descriptor descriptor{};
            if (!query || !deactivate || !release ||
                query(Retained->Instance, UE_LIFETIME_ABI_MAJOR, UE_LIFETIME_ABI_MINOR,
                      UE_LIFETIME_DESCRIPTOR_V1_SIZE, &descriptor) != UE_ABI_OK ||
                descriptor.struct_size != UE_LIFETIME_DESCRIPTOR_V1_SIZE ||
                descriptor.abi_major != UE_LIFETIME_ABI_MAJOR ||
                descriptor.abi_minor != UE_LIFETIME_ABI_MINOR ||
                descriptor.flags != UE_LIFETIME_MODULE_RELEASE_ELIGIBLE ||
                deactivate(Retained->Instance) != UE_ABI_OK ||
                release(Retained->Instance) != UE_ABI_OK)
                return false;
            Retained->Instance = nullptr;
            return Catalog->Entries().empty();
        }

        ExtensionMetadata MetadataValue;
        native::SRetainedNativeAttempt* Retained;
        std::array<std::shared_ptr<ContributionDescriptor>, 2> Owned{};
        std::unique_ptr<ContributionCatalog> Catalog = std::make_unique<ContributionCatalog>();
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
#if defined(UE_NATIVE_LIFETIME_ALLOCATION_BENCHMARK)
        (void)sample;
        ue::benchmarks::SAllocationStats stats{};
        bool success = false;
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            success = operation();
        }
        Check(success);
        // Removal replaces catalog storage allocated during setup; report
        // allocations and frees separately rather than assert false balance.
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
#if defined(UE_NATIVE_LIFETIME_ALLOCATION_BENCHMARK)
        std::cout << name << ": 7 operations, C++ allocations " << result.Allocations << ", bytes "
                  << result.Bytes << ", releases " << result.Releases << '\n';
#else
        std::ranges::sort(result.Time);
        std::cout << name << " min/median/max (us): " << result.Time.front() << '/'
                  << result.Time[3] << '/' << result.Time.back() << '\n';
#endif
    }

    void Benchmark(const std::filesystem::path& path, std::string_view digest,
                   const std::filesystem::path& marker)
    {
        Definitions definitions;
        Measurements reference{}, engine{};
        for (std::size_t sample = 0; sample < reference.Time.size(); ++sample)
        {
            Reference ref{path, digest, definitions};
            Session session{path, digest, definitions};
            const auto observation = Evidence(session.MetadataValue);
            const auto prior = Marker(marker);
            const auto refOperation = [&] { return ref.Remove(); };
            const auto ueOperation = [&]
            {
                if (!session.Lifetime.Quiesce(session.Index, observation, Trust, Policy))
                    return false;
                const auto receipt =
                    session.Lifetime.Finish(session.Index, observation, Trust, Retain);
                return receipt && receipt->InstanceReleased &&
                       receipt->Module == EModuleDisposition::RetainedHostPolicy &&
                       session.Publication.Count() == 0;
            };
            if (sample % 2 == 0)
            {
                Measure(refOperation, reference, sample);
                Measure(ueOperation, engine, sample);
            }
            else
            {
                Measure(ueOperation, engine, sample);
                Measure(refOperation, reference, sample);
            }
            Check(Marker(marker) == prior + "LDRLDR");
        }
        Report("Reference removal", reference);
        Report("Universal Engine removal", engine);

#if defined(UE_NATIVE_LIFETIME_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope tracking{control};
            void* allocation = ::operator new(1);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.Deallocations == 1);

        Session baseline{path, digest, definitions};
        const auto observation = Evidence(baseline.MetadataValue);
        const auto scalar = Take(ContributionId::Parse("demo.scalar"));
        ue::benchmarks::SAllocationStats acquireStats{}, quiesceStats{}, finishStats{};
        {
            const ue::benchmarks::AllocationScope tracking{acquireStats};
            auto lease = Take(baseline.Publication.Acquire(scalar, {1, 0, 0}));
            Check(lease.View());
        }
        {
            const ue::benchmarks::AllocationScope tracking{quiesceStats};
            Check(baseline.Lifetime.Quiesce(baseline.Index, observation, Trust, Policy));
        }
        {
            const ue::benchmarks::AllocationScope tracking{finishStats};
            Check(baseline.Lifetime.Finish(baseline.Index, observation, Trust, Retain));
        }
        Check(acquireStats.Attempts > 0 && quiesceStats.Attempts > 0 && finishStats.Attempts > 0);

        for (std::uint64_t attempt = 1; attempt <= acquireStats.Attempts; ++attempt)
        {
            Session session{path, digest, definitions};
            const auto observed = Evidence(session.MetadataValue);
            ue::benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = attempt;
            {
                const ue::benchmarks::AllocationScope tracking{stats};
                const auto failed = session.Publication.Acquire(scalar, {1, 0, 0});
                Check(!failed &&
                      failed.error() == std::make_error_code(std::errc::not_enough_memory));
            }
            Check(stats.Attempts == attempt && session.Publication.Count() == 2);
            Check(session.Publication.Acquire(scalar, {1, 0, 0}));
            Check(session.Lifetime.Quiesce(session.Index, observed, Trust, Policy));
            Check(session.Lifetime.Finish(session.Index, observed, Trust, Retain));
        }
        for (std::uint64_t attempt = 1; attempt <= quiesceStats.Attempts; ++attempt)
        {
            Session session{path, digest, definitions};
            const auto observed = Evidence(session.MetadataValue);
            const auto prior = Marker(marker);
            ue::benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = attempt;
            {
                const ue::benchmarks::AllocationScope tracking{stats};
                const auto failed =
                    session.Lifetime.Quiesce(session.Index, observed, Trust, Policy);
                Check(RefusedRemoval(failed, ERemovalReason::ResourceExhausted));
            }
            Check(stats.Attempts == attempt && session.Publication.Count() == 2 &&
                  session.Coordinator.State(session.Index) == EActivationState::Active &&
                  Marker(marker) == prior);
            Check(session.Lifetime.Quiesce(session.Index, observed, Trust, Policy));
            Check(session.Lifetime.Finish(session.Index, observed, Trust, Retain));
        }
        for (std::uint64_t attempt = 1; attempt <= finishStats.Attempts; ++attempt)
        {
            Session session{path, digest, definitions};
            const auto observed = Evidence(session.MetadataValue);
            Check(session.Lifetime.Quiesce(session.Index, observed, Trust, Policy));
            const auto prior = Marker(marker);
            ue::benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = attempt;
            {
                const ue::benchmarks::AllocationScope tracking{stats};
                const auto failed = session.Lifetime.Finish(session.Index, observed, Trust, Retain);
                Check(RefusedRemoval(failed, ERemovalReason::ResourceExhausted));
            }
            Check(stats.Attempts == attempt && session.Publication.Count() == 0 &&
                  session.Coordinator.State(session.Index) == EActivationState::Quiescing &&
                  Marker(marker) == prior);
            Check(session.Lifetime.Finish(session.Index, observed, Trust, Retain));
            Check(Marker(marker) == prior + "LDR");
        }
        std::cout << "Injected lease allocation failures: " << acquireStats.Attempts << '/'
                  << acquireStats.Attempts << '\n';
        std::cout << "Injected quiescence allocation failures: " << quiesceStats.Attempts << '/'
                  << quiesceStats.Attempts << '\n';
        std::cout << "Injected removal allocation failures: " << finishStats.Attempts << '/'
                  << finishStats.Attempts << '\n';
#endif
    }
#endif
} // namespace

int main(int argc, char** argv)
{
    if (argc != 18)
        return 1;
    const std::filesystem::path marker{argv[17]};
#if defined(UE_NATIVE_LIFETIME_BENCHMARK) || defined(UE_NATIVE_LIFETIME_ALLOCATION_BENCHMARK)
    Benchmark(argv[1], argv[2], marker);
#else
    Tests(argv, marker);
#endif
    std::cout << "Native lifetime: OK\n";
    return 0;
}
