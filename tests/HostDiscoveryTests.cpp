#include "../app/host/Commands.hpp"
#include "../app/host/CompositionExecution.hpp"
#include "../app/host/CompositionNative.hpp"
#include "../app/host/CompositionSelection.hpp"
#include "../app/host/CompositionSession.hpp"
#include "../app/host/CompositionStructure.hpp"
#include "../examples/sdk-consumer/NativePublicationFixture.hpp"

#if defined(UE_DISCOVERY_ALLOCATIONS)
#include "../benchmarks/AllocationTracking.hpp"
#endif
#if defined(UE_DISCOVERY_TIMING)
#include "../app/host/Foreground.hpp"
#include "../app/host/LocalControl.hpp"

#include <chrono>
#endif

namespace
{
    namespace host = ue::host;

#if defined(UE_DISCOVERY_TIMING)
    // Paired in-process assembly reference, separate from allocation tracking.
    // Includes startup and cleanup in the resident total. No timing threshold.
    void ControlTiming()
    {
        using Clock = std::chrono::steady_clock;
        using Duration = std::chrono::nanoseconds;
        host::ForegroundHost owner;
        Check(owner.Start());
        for (const int count : {1, 64, 1024})
            for (int sample = 0; sample < 5; ++sample)
                for (const bool gated : {sample % 2 == 0, sample % 2 != 0})
                {
                    const auto begin = Clock::now();
                    host::ControlGate gate{owner, host::EControl::Status, Clock::time_point::max()};
                    const auto ready = Clock::now();
                    for (int i = 0; i < count; ++i)
                    {
                        if (gated)
                            Check(gate.Apply(host::EControl::Status, 0) == 4);
                        else
                        {
                            const auto value = owner.Snapshot();
                            Check(value.State == host::EForegroundState::Ready && !value.Active);
                        }
                    }
                    const auto end = Clock::now();
                    std::cout << "Local status checks=" << count << " sample=" << sample
                              << " gated=" << gated << " setup_ns="
                              << std::chrono::duration_cast<Duration>(ready - begin).count()
                              << " operations_ns="
                              << std::chrono::duration_cast<Duration>(end - ready).count() << '\n';
                }
        Check(owner.RequestDrain());
    }

    void ForegroundTiming()
    {
        using Clock = std::chrono::steady_clock;
        using Duration = std::chrono::nanoseconds;
        for (const int count : {1, 64, 1024})
        {
            for (int sample = 0; sample < 5; ++sample)
            {
                Duration reference{};
                Duration resident{};
                Duration setup{};
                Duration operations{};
                for (const bool foreground : {sample % 2 == 0, sample % 2 != 0})
                {
                    const auto begin = Clock::now();
                    if (foreground)
                    {
                        {
                            host::ForegroundHost owner;
                            Check(owner.Start());
                            const auto ready = Clock::now();
                            setup = std::chrono::duration_cast<Duration>(ready - begin);
                            for (int index = 0; index < count; ++index)
                                Check(owner.Submit() == host::EForegroundWork::Completed);
                            operations = std::chrono::duration_cast<Duration>(Clock::now() - ready);
                            Check(owner.RequestDrain());
                        }
                        resident = std::chrono::duration_cast<Duration>(Clock::now() - begin);
                    }
                    else
                    {
                        for (int index = 0; index < count; ++index)
                        {
                            host::Environment environment;
                            Check(environment.Start() && environment.CheckContributionCapacity(0) &&
                                  environment.Stop());
                        }
                        reference = std::chrono::duration_cast<Duration>(Clock::now() - begin);
                    }
                }
                std::cout << "Foreground timing checks=" << count << " sample=" << sample
                          << " reference_ns=" << reference.count()
                          << " resident_total_ns=" << resident.count()
                          << " readiness_ns=" << setup.count()
                          << " resident_operations_ns=" << operations.count() << '\n';
            }
        }
    }
#endif

    // Only the isolated test launcher supplies these paths and digests.
    // The test assumes a trusted build directory, runner and import closure.
    struct Approved
    {
        std::span<const host::SModule> Modules;
        bool Enabled = true;
    };

    bool Allowed(const ExtensionMetadata& metadata, void* context) noexcept
    {
        const auto& policy = *static_cast<Approved*>(context);
        return policy.Enabled &&
               std::ranges::any_of(policy.Modules, [&](const auto& module)
                                   { return module.Declaration.Matches(metadata); });
    }

    ETrustDecision AdmitTestArtifact(const ExtensionMetadata& metadata,
                                     const SHostEvidence& observed, void* context) noexcept
    {
        return Allowed(metadata, context) && observed.ObservedSha256 == metadata.DeclaredSha256()
                   ? ETrustDecision::Approved
                   : ETrustDecision::Denied;
    }

    bool TestLocation(ENativeEnvironmentStage, const ExtensionMetadata& metadata,
                      const std::filesystem::path& path, void* context) noexcept
    {
        const auto& policy = *static_cast<Approved*>(context);
        return policy.Enabled &&
               std::ranges::any_of(
                   policy.Modules, [&](const auto& module)
                   { return module.Declaration.Matches(metadata) && module.Path == path; });
    }

    auto Offers(const Definitions& definitions, std::uint32_t minor)
    {
        return std::array{host::SOffer{Take(ContributionId::Parse("demo.scalar")),
                                       {1, minor, 0},
                                       Take(ContributionKindId::Parse("demo.operation")),
                                       definitions.Pure},
                          host::SOffer{Take(ContributionId::Parse("demo.protected")),
                                       {1, minor, 0},
                                       Take(ContributionKindId::Parse("demo.operation")),
                                       definitions.Protected}};
    }

    struct TestContext
    {
        host::Environment& Owner;
        const host::SProfile& Profile;
        std::vector<host::SListing> Rows;
    };

    bool Exercise(host::Discovery& discovery, void* context)
    {
        auto& test = *static_cast<TestContext*>(context);
        test.Rows = discovery.Snapshot();
        Check(test.Rows.size() == 4 && test.Rows[0].Origin == "demo.base" &&
              test.Rows[2].Origin == "demo.child");
        Check(!test.Owner.Stop());
        Check(host::Discovery::Run(test.Owner, test.Profile, Exercise, context).Failure ==
              host::EDiscoveryError::Busy);
        const auto& base = test.Profile.Modules[1].Declaration.Id();
        const auto& child = test.Profile.Modules[0].Declaration.Id();
        const auto id = Take(ContributionId::Parse("demo.scalar"));
        const auto ambiguous = discovery.Acquire(id);
        Check(!ambiguous && ambiguous.error() == make_error_code(EErrorCode::Ambiguous));
        {
            host::SPlanSelection selection;
            const auto& module = test.Profile.Modules[0];
            selection.Leaves.push_back({0, 0, {&module, &module.Offers[0]}});
            selection.Leaves.push_back({1, 0, {&module, &module.Offers[1]}});
            const auto leases = Take(host::AcquireCompositionLeases(discovery, selection));
            Check(leases.size() == 2 && leases[0]->Lease && leases[0]->Lease->View() &&
                  leases[1]->Lease && leases[1]->Lease->View() &&
                  leases[0]->Binding.Contribution().Descriptor().Origin() == child &&
                  leases[1]->Binding.Contribution().Descriptor().Id().Text() == "demo.protected");
            selection.Leaves[1].Selected.Module = &test.Profile.Modules[1];
            Check(!host::AcquireCompositionLeases(discovery, selection));
        }
        const auto blocked = discovery.Withdraw(base);
        Check(!blocked && blocked.error() == ERemovalReason::DependentPresent);
        {
            auto lease = Take(discovery.Acquire(id, SVersion{1, 1, 0}));
            const auto held = discovery.Withdraw(child);
            Check(!held && held.error() == ERemovalReason::OutstandingLeases);
            Check(!discovery.Acquire(id, SVersion{1, 1, 0}) && lease.View());
            Check(discovery.Snapshot().size() == 2 && discovery.Acquire(id));
        }
        const auto receipt = Take(discovery.Withdraw(child));
        Check(receipt.InstanceReleased && receipt.Module == EModuleDisposition::RetainedHostPolicy);
        Check(!discovery.Withdraw(child));
        return true;
    }

    bool Unexpected(host::Discovery&, void*)
    {
        Check(false);
        return false;
    }

    bool Observe(host::Discovery& discovery, void*)
    {
        const auto entries = discovery.Snapshot();
        return entries.size() == 2 && entries[0].Id == "demo.scalar" &&
               entries[1].Id == "demo.protected";
    }

    void Refusals(host::Environment& owner, host::SProfile profile, const Definitions& definitions)
    {
        using enum host::EDiscoveryError;
        auto& policy = *static_cast<Approved*>(profile.Trust.Context);
        const auto original = profile.Modules;
        const auto refuse = [&](host::EDiscoveryError error)
        {
            const auto report = host::Discovery::Run(owner, profile, Unexpected, nullptr);
            Check(report.Failure == error && !report.NativeCodeMayHaveRun && !report.Cleanup);
        };
        Check(!host::FitsInventory({&profile, 1}, 3) && host::FitsInventory({&profile, 1}, 4));
        policy.Enabled = false;
        refuse(Trust);
        policy.Enabled = true;
        const auto trust = profile.Trust;
        profile.Trust = {};
        refuse(Trust);
        profile.Trust = trust;
        profile.Modules = original.first(1);
        refuse(Dependencies);
        auto conflicting = Offers(definitions, 0);
        const auto& base = original[1];
        const auto& child = original[0];
        const std::array duplicates{
            base, host::SModule{child.Declaration, child.Path, child.Evidence, conflicting}};
        profile.Modules = duplicates;
        refuse(Inventory);
        const std::array wrongOrigin{
            host::SModule{child.Declaration, child.Path, base.Evidence, child.Offers}};
        profile.Modules = wrongOrigin;
        refuse(Trust);
        const auto runWith = [&](const ExtensionMetadata& other, host::EDiscoveryError expected)
        {
            const std::array modules{child,
                                     host::SModule{other, base.Path, Evidence(other), base.Offers}};
            policy.Modules = modules;
            profile.Modules = modules;
            refuse(expected);
            policy.Modules = original;
            profile.Modules = original;
        };
        runWith(child.Declaration, Dependencies);
        const std::array cycle{SDependencyDeclaration{
            "demo.child", EDependencyKind::Required, {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
        runWith(Metadata("demo.base", base.Evidence.ObservedSha256, cycle), Dependencies);
        const std::array abiVersions{ue::abi::SAbiVersion{9, 0}};
        runWith(Take(ExtensionMetadata::Create(1, "demo.base", {1, 0, 0}, abiVersions,
                                               base.Evidence.ObservedSha256)),
                Incompatible);
        const std::array substituted{
            host::SModule{base.Declaration, child.Path, base.Evidence, base.Offers}};
        profile.Modules = substituted;
        refuse(Trust);
        // Same selected location, different actual bytes. The protected loader
        // must reject them before the producer's OS entry point.
        policy.Modules = substituted;
        refuse(Preparation);
        policy.Modules = original;
    }

    struct SCompositionProbe
    {
        const NativeRepresentation* Representation;
        std::size_t* Calls;
    };

    TResult<void> Increment(ValueView state, ArgumentSequenceView inputs,
                            InvocationOutputWriter& writer)
    {
        const auto* probe = state.TryGet<SCompositionProbe>();
        const auto* value = inputs.size() == 1
                                ? inputs.front().Value.NativeView().TryGet<std::uint64_t>()
                                : nullptr;
        if (!probe || !value || *value == UINT64_MAX)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        ++*probe->Calls;
        auto output = Take(
            SemanticValue::Bind(*probe->Representation, Value::Make<std::uint64_t>(*value + 1)));
        return writer.Add("output", std::move(output));
    }

    TResult<void> AdmitSequence(const composition::CompositionDefinition&, ArgumentSequenceView)
    {
        return {};
    }

    TResult<void> AdmitControl(ContractView, ArgumentSequenceView)
    {
        return {};
    }

    TResult<void> AdmitComposed(const ContributionBinding& binding,
                                const composition::SComposedEndpoint& endpoint,
                                ArgumentSequenceView, SArgumentValidationPolicy)
    {
        if (&binding.Contribution().Descriptor() != &endpoint.Contribution.Descriptor())
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        return {};
    }

    void ExecutableCompositionTests(const host::SProfile& profile, const Definitions& definitions,
                                    const std::filesystem::path& marker)
    {
        const std::string source =
            R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},)"
            R"("entry":"root","definitions":[{"name":"inc","kind":"sequence","nodes":[)"
            R"({"name":"step","contribution":{"id":"demo.scalar","version":"1.0.0"},)"
            R"("contract":{"id":"demo.scalar_contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"input":"input"}}}],)"
            R"("outputs":{"output":{"node":"step","output":"output"}}},)"
            R"({"name":"root","kind":"repetition","max_iterations":2,)"
            R"("predicate":{"input":"input","op":"less_than",)"
            R"("constant":{"type":"uint64","value":"42"}},)"
            R"("body":{"definition":"inc","inputs":{"input":"input"},)"
            R"("outputs":{"input":"output"}},)"
            R"("finalizer":{"definition":"inc","inputs":{"input":"input"},)"
            R"("outputs":{"output":"output"}}}]})";
        const auto plan = Take(host::ParseCompositionPlan(source));
        const auto selection = Take(host::SelectCompositionPlan(profile, plan, 4));
        const auto structure = Take(host::CompileCompositionStructure(plan, selection));
        const auto& selected = selection.Leaves.front().Selected;
        const auto& offer = *selected.Offer;
        // Test-only local endpoint with the exact declared identity. This is
        // not a native publication or an integration/authority test.
        auto descriptor = Take(ContributionDescriptor::Create(offer.Id, offer.Version, offer.Kind,
                                                              selected.Module->Declaration.Id()));
        const auto contribution = Take(ContributionView::Create(descriptor, offer.Contract));
        const auto binding = Take(ContributionBinding::Create(offer.Contract, contribution));
        std::size_t calls = 0;
        const SCompositionProbe state{&definitions.Rep, &calls};
        const auto endpoint =
            Take(InvocationEndpoint::Create(contribution, Increment, ValueView::Borrow(state)));
        const std::array leaves{host::SExecutionLeaf{
            0, {0, binding, composition::SNativeSequenceEndpoint{endpoint, InvokePolicy}}}};
        constexpr host::SCompositionPolicies policies{{AdmitSequence, nullptr, {true}},
                                                      {AdmitControl, nullptr, {true}},
                                                      {AdmitComposed, nullptr, {true}}};
        const auto executable =
            Take(host::CompileExecutableComposition(plan, *structure, selection, leaves, policies));
        const std::array<authority::AuthorityScopeView, 1> empty{};
        const std::array scopes{
            composition::ComposedScope{composition::SControlScopes{empty, empty, empty}}};
        const auto ownedScopes =
            Take(host::IssueCompositionScopes(plan, selection, leaves, *executable, {},
                                              {host::Clock::now() + std::chrono::minutes{1}}));
        Check(ownedScopes->Views().size() == 1 && executable->Validate(ownedScopes->Views()) &&
              calls == 0);
        const auto ownedControl =
            std::get<composition::SControlScopes>(ownedScopes->Views().front());
        Check(ownedControl.Predicate.size() == 1 && ownedControl.First.size() == 1 &&
              ownedControl.Second.size() == 1 && ownedControl.First.front().empty() &&
              ownedControl.Second.front().empty());
        Check(executable->Validate(scopes) && calls == 0);
        Check(!executable->Validate({}) && calls == 0);
        Check(!host::CompileExecutableComposition(plan, *structure, selection, {}, policies));
        Check(!host::CompileExecutableComposition(plan, *structure, selection, leaves, {}));
        const auto exercise = [&](std::uint64_t input, std::uint64_t expected,
                                  std::size_t expectedCalls, std::size_t completed)
        {
            calls = 0;
            const auto result =
                executable->Execute(Inputs(definitions, input), ownedScopes->Views());
            Check(result && result->CompletedInvocations() == completed && calls == expectedCalls);
            const auto outputs = result->Arguments();
            Check(outputs.size() == 1 && outputs.front().Name == "output");
            const auto* scalar = outputs.front().Value.NativeView().TryGet<std::uint64_t>();
            Check(scalar && *scalar == expected);
        };
        exercise(40, 43, 3, 6);
        exercise(42, 43, 1, 2);
        calls = 0;
        const std::uint64_t initial = 39;
        const auto failure = executable->Execute(Inputs(definitions, initial), scopes);
        Check(!failure && failure.error().Error == std::errc::value_too_large && calls == 2);
        calls = 0;
        const auto stopped = executable->Execute(Inputs(definitions, initial), scopes,
                                                 {{}, host::Clock::time_point::min()});
        Check(!stopped && stopped.error().Error == std::errc::timed_out && calls == 0);
        Check(Marker(marker).empty());
    }

    void PlanSelectionTests(const host::SProfile& profile, const Definitions& definitions,
                            const std::filesystem::path& marker)
    {
        const std::string source =
            R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},)"
            R"("entry":"run","definitions":[{"name":"run","kind":"sequence","nodes":[)"
            R"({"name":"first","contribution":{"id":"demo.scalar","version":"1.0.0"},)"
            R"("contract":{"id":"demo.scalar_contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"input":"input"}}},)"
            R"({"name":"second","contribution":{"id":"demo.protected","version":"1.1.0"},)"
            R"("contract":{"id":"demo.protected_contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"node":"first","output":"output"}}}],)"
            R"("outputs":{"output":{"node":"second","output":"output"}}}]})";
        const auto plan = Take(host::ParseCompositionPlan(source));
        const auto selected = host::SelectCompositionPlan(profile, plan, 4);
        Check(selected && selected->Representation == &definitions.Rep &&
              selected->Leaves.size() == 2 && selected->Leaves[0].Definition == 0 &&
              selected->Leaves[0].Node == 0 &&
              selected->Leaves[0].Selected.Module == &profile.Modules[1] &&
              selected->Leaves[1].Selected.Module == &profile.Modules[0]);
        const auto structure = Take(host::CompileCompositionStructure(plan, *selected));
        const auto* definition = structure->Definitions[structure->Entry];
        if (!definition || !definition->Interface || !definition->Graph)
        {
            Check(false);
            return;
        }
        Check(definition->Graph && definition->Graph->Nodes().size() == 2 &&
              definition->Graph->Connections().size() == 3 &&
              definition->Interface->Declarations->Properties().size() == 2);
        Check(&definition->Graph->Nodes()[0].Contract.Signature() == &definitions.Pure.Signature());
        Check(definition->Interface->Signature.Inputs().front().Representation() ==
              &definitions.Rep);
        Check(definition->Interface->Declarations->Find(
            EContractPropertyKind::Effect, Take(ContractPropertyId::Parse("demo.effect"))));
        Check(!structure->Boolean);

        // Reuse the same leaf sequence as body and finalizer and then use the
        // control twice from a parent graph. Structural validation is passive.
        auto composed = source;
        composed.replace(composed.find(R"("entry":"run")"),
                         std::string_view{R"("entry":"run")"}.size(), R"("entry":"root")");
        composed.resize(composed.size() - 2);
        composed += R"(,{"name":"repeat","kind":"repetition","max_iterations":2,)"
                    R"("predicate":{"input":"input","op":"less_than",)"
                    R"("constant":{"type":"uint64","value":"42"}},)"
                    R"("body":{"definition":"run","inputs":{"input":"input"},)"
                    R"("outputs":{"input":"output"}},)"
                    R"("finalizer":{"definition":"run","inputs":{"input":"input"},)"
                    R"("outputs":{"output":"output"}}},)"
                    R"({"name":"root","kind":"graph","nodes":[{"name":"one","definition":"repeat",)"
                    R"("inputs":{"input":{"input":"input"}}},{"name":"two","definition":"repeat",)"
                    R"("inputs":{"input":{"node":"one","output":"output"}}}],)"
                    R"("outputs":{"output":{"node":"two","output":"output"}}}]})";
        const auto composedPlan = Take(host::ParseCompositionPlan(composed));
        const auto chosen = Take(host::SelectCompositionPlan(profile, composedPlan, 4));
        const auto compiled = Take(host::CompileCompositionStructure(composedPlan, chosen));
        const auto* sequence = compiled->Definitions[0];
        const auto* repetition = compiled->Definitions[1];
        const auto* root = compiled->Definitions[2];
        Check(compiled->Entry == 2 && compiled->Owners.size() == 3 && compiled->Boolean &&
              sequence->StateGraph && repetition->PredicateGraph && root->Graph);
        Check(sequence->StateInterface->Signature.Outputs().front().Name() == "input" &&
              repetition->PredicateInterface->Signature.Outputs().front().Representation() ==
                  compiled->Boolean.get());
        Check(root->Graph->Nodes().size() == 2 &&
              &root->Graph->Nodes()[0].Contract.Signature() == &repetition->Interface->Signature &&
              &root->Graph->Nodes()[1].Contract.Signature() == &repetition->Interface->Signature &&
              root->Interface->Declarations->Properties().size() == 2);

        const auto refuse = [&](std::string_view before, std::string_view after, host::ECode code)
        {
            auto bytes = source;
            bytes.replace(bytes.find(before), before.size(), after);
            const auto result =
                host::SelectCompositionPlan(profile, Take(host::ParseCompositionPlan(bytes)), 4);
            Check(!result && result.error() == code);
        };
        refuse("demo.scalar", "demo.absent", host::ECode::NotFound);
        refuse("1.1.0", "1.2.0", host::ECode::NotFound);
        refuse("demo.protected_contract", "demo.scalar_contract", host::ECode::Incompatible);
        auto changed = profile;
        const std::array duplicates{profile.Modules[1], profile.Modules[1]};
        changed.Modules = duplicates;
        const auto ambiguous = host::SelectCompositionPlan(changed, plan, 4);
        Check(!ambiguous && ambiguous.error() == host::ECode::Ambiguous);
        const std::array duplicateContracts{definitions.Pure, definitions.Pure,
                                            definitions.Protected};
        changed = profile;
        changed.Contracts = duplicateContracts;
        const auto repeated = host::SelectCompositionPlan(changed, plan, 4);
        Check(!repeated && repeated.error() == host::ECode::Ambiguous);

        // A separate representation with the same native type and identity
        // text is not the same live representation association.
        auto otherRep = Representation();
        auto signature = Signature("demo.other_contract", otherRep);
        auto declarations = Declarations(signature, true);
        auto other = Take(
            ContractView::Create(std::cref(signature), {std::nullopt, std::cref(declarations)}));
        auto childOffers = Offers(definitions, 1);
        childOffers[1].Contract = other;
        const std::array modules{host::SModule{profile.Modules[0].Declaration,
                                               profile.Modules[0].Path, profile.Modules[0].Evidence,
                                               childOffers},
                                 profile.Modules[1]};
        const std::array contracts{definitions.Pure, definitions.Protected, other};
        changed = profile;
        changed.Modules = modules;
        changed.Contracts = contracts;
        auto bytes = source;
        bytes.replace(bytes.find("demo.protected_contract"),
                      std::string_view{"demo.protected_contract"}.size(), "demo.other_contract");
        const auto incompatible =
            host::SelectCompositionPlan(changed, Take(host::ParseCompositionPlan(bytes)), 4);
        Check(!incompatible && incompatible.error() == host::ECode::Incompatible);
        const auto capacity = host::SelectCompositionPlan(profile, plan, 3);
        Check(!capacity && capacity.error() == host::ECode::LimitExceeded);
        const host::SDeadline expired{host::Clock::time_point::min()};
        const auto late = host::SelectCompositionPlan(profile, plan, 4, &expired);
        Check(!late && late.error() == host::ECode::DeadlineExceeded);
        Check(Marker(marker).empty());
    }

    void Tests(const host::SProfile& profile, const Definitions& definitions,
               const std::filesystem::path& marker)
    {
        host::Environment owner{
            Take(host::ParseConfiguration(R"({"schema":1,"limits":{"max_contributions":4}})"))};
        Check(owner.Start());
        host::Environment small{
            Take(host::ParseConfiguration(R"({"schema":1,"limits":{"max_contributions":3}})"))};
        Check(small.Start());
        Check(host::Discovery::Run(small, profile, Unexpected, nullptr).Failure ==
              host::EDiscoveryError::Capacity);
        Check(small.Stop());
        PlanSelectionTests(profile, definitions, marker);
        ExecutableCompositionTests(profile, definitions, marker);
        Refusals(owner, profile, definitions);
        Check(Marker(marker).empty());
        TestContext context{owner, profile, {}};
        const auto report = host::Discovery::Run(owner, profile, Exercise, &context);
        Check(report.Failure == host::EDiscoveryError::None && !report.Cleanup &&
              report.OptionalOmissions == 1 && report.ReleasedInstances == 2 &&
              report.RetainedModules == 2);
        Check(Marker(marker) == "XBAQDDXBAQDDLDRLDR" && context.Rows[2].Version.Minor == 1);
        const auto& base = profile.Modules[1];
        auto offers = Offers(definitions, 0);
        auto changed = profile;
        std::array modules{host::SModule{base.Declaration, base.Path, base.Evidence, offers}};
        changed.Modules = modules;
        const auto mismatch = [&]
        {
            const auto failure = host::Discovery::Run(owner, changed, Unexpected, nullptr);
            Check(failure.Failure == host::EDiscoveryError::Verification && !failure.Cleanup &&
                  failure.ReleasedInstances == 1);
        };
        modules[0].Offers = std::span{offers}.first(1);
        mismatch();
        modules[0].Offers = offers;
        offers[0].Kind = Take(ContributionKindId::Parse("demo.other"));
        mismatch();
        offers = Offers(definitions, 0);
        offers[0].Contract = definitions.Protected;
        mismatch();
        offers = Offers(definitions, 0);
        offers[0].Id = Take(ContributionId::Parse("demo.missing"));
        mismatch();
        Check(owner.Stop());
    }
} // namespace

#if defined(UE_DISCOVERY_ALLOCATIONS) || defined(UE_DISCOVERY_TIMING)
#include "HostCompositionProbe.hpp"
#include "HostDiscoveryProbe.hpp"
#endif

#include "HostInvocation.hpp"

namespace
{
    struct SCompositionApprovalProbe
    {
        std::size_t Plans = 0;
        std::size_t Nodes = 0;
        bool Allowed = true;
        bool NodeAllowed = true;
    };

    bool AllowPlan(const host::SCompositionPlan&, std::uint64_t, void* context) noexcept
    {
        auto& probe = *static_cast<SCompositionApprovalProbe*>(context);
        ++probe.Plans;
        return probe.Allowed;
    }

    bool AllowNode(const host::SCompositionPlan& plan, std::size_t definition, std::size_t node,
                   const host::SOffer& offer, std::uint64_t, void* context) noexcept
    {
        auto& probe = *static_cast<SCompositionApprovalProbe*>(context);
        ++probe.Nodes;
        return probe.NodeAllowed && definition < plan.Definitions.size() &&
               node < plan.Definitions[definition].Nodes.size() &&
               offer.Kind.Text() == "demo.operation";
    }

    int CompositionFixture(host::SProfile profile, Operator& control,
                           const std::filesystem::path& marker, std::string_view mode)
    {
        SCompositionApprovalProbe probe;
        profile.Composition = {AllowPlan, AllowNode, &probe};
        const bool validate = mode == "validate_cli";
        if (validate)
        {
            // Structural validation cannot depend on admission or trust.
            profile.Trust = {};
            profile.Admission = {};
            profile.Invocation = {};
            profile.Composition = {};
        }
        else if (mode == "compose_cli_missing_authority")
            profile.Invocation.Approve = nullptr;
        else if (mode == "compose_cli_node_denied")
            probe.NodeAllowed = false;
        else if (mode == "compose_cli_producer_denied")
            control.Allowed = false;
        else if (mode == "compose_cli_wrong_authority")
            control.WrongRequirement = true;
        else if (mode == "compose_cli_expired_authority")
            control.Expired = true;
        else if (mode == "compose_cli_throw")
            control.Throw = true;
        using Path = std::filesystem::path;
        auto plan = marker;
        plan += ".plan.json";
        auto request = marker;
        request += ".run.json";
        std::array args{
            Path{"fixture"}.native(),   Path{validate ? "validate" : "compose"}.native(),
            Path{"--profile"}.native(), Path{"demo.fixture"}.native(),
            Path{"--plan"}.native(),    plan.native(),
            Path{"--request"}.native(), request.native()};
        std::array pointers{args[0].data(), args[1].data(), args[2].data(), args[3].data(),
                            args[4].data(), args[5].data(), args[6].data(), args[7].data()};
        const int result = host::RunHost(validate ? 6 : 8, pointers.data(), {&profile, 1});
        if (validate)
            Check(probe.Plans == 0 && probe.Nodes == 0 && control.Effects == 0 &&
                  Marker(marker).empty());
        else if (mode == "compose_cli_throw")
            Check(control.Effects == 1);
        else if (mode != "compose_cli")
            Check(control.Effects == 0);
        return result;
    }

    void NativeCompositionTests(host::SProfile profile, Operator& control,
                                const std::filesystem::path& marker, std::string_view mode)
    {
        host::Environment owner;
        Check(owner.Start());
        control.Owner = &owner;
        SCompositionApprovalProbe probe;
        profile.Composition = {AllowPlan, AllowNode, &probe};
        const auto deadline = host::SDeadline{host::Clock::now() + std::chrono::minutes{1}};
        const auto request = Take(host::ParseCompositionRequest(
            R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},)"
            R"("inputs":{"input":{"type":"uint64","value":"40"}},"timeout_ms":60000})"));
        const auto pure = Take(host::ParseCompositionPlan(
            R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},)"
            R"("entry":"root","definitions":[{"name":"inc","kind":"sequence","nodes":[)"
            R"({"name":"step","contribution":{"id":"demo.scalar","version":"1.0.0"},)"
            R"("contract":{"id":"demo.scalar_contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"input":"input"}}}],)"
            R"("outputs":{"output":{"node":"step","output":"output"}}},)"
            R"({"name":"root","kind":"repetition","max_iterations":2,)"
            R"("predicate":{"input":"input","op":"less_than",)"
            R"("constant":{"type":"uint64","value":"42"}},)"
            R"("body":{"definition":"inc","inputs":{"input":"input"},)"
            R"("outputs":{"input":"output"}},)"
            R"("finalizer":{"definition":"inc","inputs":{"input":"input"},)"
            R"("outputs":{"output":"output"}}}]})"));
        const auto protectedPlan = Take(host::ParseCompositionPlan(
            R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},"entry":"run",)"
            R"("definitions":[{"name":"run","kind":"sequence","nodes":[)"
            R"({"name":"one","contribution":{"id":"demo.protected","version":"1.1.0"},)"
            R"("contract":{"id":"demo.protected_contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"input":"input"}}}],)"
            R"("outputs":{"output":{"node":"one","output":"output"}}}]})"));
        const auto& plan =
            mode == "composition" || mode == "composition_denied" ? pure : protectedPlan;
        if (mode == "composition_denied")
            probe.Allowed = false;
        if (mode == "composition_revoked")
            control.Revoke = true;
        const auto outcome = host::ComposeRequest(owner, profile, plan, request, deadline);
        const auto& status = outcome.Status;
        const auto report = [&]()
        {
            std::cerr << "Composition " << mode << ": code=" << static_cast<int>(status.Code)
                      << ", phase=" << static_cast<int>(status.Phase)
                      << ", output=" << status.Output.value_or(0)
                      << ", producer calls=" << outcome.ProducerCalls
                      << ", completed=" << outcome.CompletedInvocations
                      << ", leaves=" << outcome.CompletedLeaves
                      << ", iterations=" << outcome.CompletedIterations
                      << ", effects entered=" << outcome.EffectsEntered
                      << ", effects completed=" << outcome.EffectsCompleted
                      << ", plan admissions=" << probe.Plans << ", node admissions=" << probe.Nodes
                      << ", cleanup=" << static_cast<int>(status.Cleanup)
                      << ", marker=" << Marker(marker) << '\n';
        };
        const auto expected = mode == "composition_denied" || mode == "composition_revoked"
                                  ? host::ECode::Denied
                                  : host::ECode::Ok;
        if (status.Code != expected)
            report();
        Check(probe.Plans == 1 && owner.State() == host::EEnvironmentState::Running &&
              !owner.RevokeActiveAuthority());
        if (mode == "composition_denied")
        {
            Check(status.Code == host::ECode::Denied && !status.NativeCodeMayHaveRun &&
                  !status.Output && probe.Nodes == 0 && Marker(marker).empty());
        }
        else if (mode == "composition_revoked")
        {
            Check(status.Code == host::ECode::Denied && !status.ProducerCalled && !status.Output &&
                  outcome.EffectsEntered == 0 && control.Effects == 0 && probe.Nodes == 1 &&
                  status.Cleanup == host::ECleanup::Complete &&
                  Marker(marker) == "XBAQDDXBAQDDLDRLDR");
        }
        else
        {
            const bool scalar = mode == "composition";
            const bool correct =
                status.Code == host::ECode::Ok && status.Output == (scalar ? 43 : 81) &&
                status.Cleanup == host::ECleanup::Complete && status.ProducerCalled &&
                outcome.ProducerCalls == (scalar ? 3u : 1u) &&
                outcome.CompletedInvocations == (scalar ? 6u : 1u) &&
                outcome.CompletedLeaves == (scalar ? 3u : 1u) &&
                outcome.CompletedIterations == (scalar ? 2u : 0u) &&
                outcome.EffectsEntered == (scalar ? 0u : 1u) &&
                outcome.EffectsCompleted == outcome.EffectsEntered &&
                control.Effects == outcome.EffectsCompleted && probe.Nodes == outcome.ProducerCalls;
            if (!correct)
                report();
            Check(correct);
            Check(Marker(marker) == (scalar ? "XBAQDDXBAQDDIIILDRLDR" : "XBAQDDXBAQDDILDRLDR"));
        }
        Check(owner.Stop());
    }
} // namespace

int main(int argc, char** argv)
{
    Check(argc == 7);
    const std::string_view mode{argv[1]};
#if defined(UE_DISCOVERY_TIMING)
    if (mode == "timing")
    {
        ControlTiming();
        ForegroundTiming();
    }
#endif
    const std::filesystem::path marker{argv[6]};
    Definitions definitions;
    const std::uint64_t value = 1;
    Check(Inputs(definitions, value).size() == 1);
    const auto base = Metadata("demo.base", argv[3]);
    const std::array dependencies{
        SDependencyDeclaration{
            "demo.base", EDependencyKind::Required, {EVersionConstraint::Exact, {1, 0, 0}, {}}},
        SDependencyDeclaration{
            "demo.absent", EDependencyKind::Optional, {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
    const auto child = Metadata("demo.child", argv[5], dependencies);
    const auto baseOffers = Offers(definitions, 0);
    const auto childOffers = Offers(definitions, 1);
    const std::array modules{host::SModule{child, argv[4], Evidence(child), childOffers},
                             host::SModule{base, argv[2], Evidence(base), baseOffers}};
    Approved policy{modules};
    host::SProfile profile{Take(ExtensionId::Parse("demo.fixture")),
                           modules,
                           definitions.Views,
                           {AdmitTestArtifact, &policy},
                           {TestLocation, &policy},
                           {Allowed, &policy}};
    Operator control;
    profile.Invocation = {AllowCall, ApproveCall, PerformCall, &control};
    if (mode == "invoke")
        return InvokeFixture(profile, marker);
    if (mode == "validate_cli" || mode.starts_with("compose_cli"))
        return CompositionFixture(profile, control, marker, mode);
    if (mode == "composition" || mode == "composition_protected" || mode == "composition_revoked" ||
        mode == "composition_denied")
    {
        NativeCompositionTests(profile, control, marker, mode);
        return 0;
    }
    if (mode == "invocation" || mode == "invoke_failure")
    {
        InvocationTests(profile, control, marker, mode == "invoke_failure");
        return 0;
    }
    if (mode == "tests")
        Tests(profile, definitions, marker);
    else if (mode == "list" || mode == "activate")
    {
        using Path = std::filesystem::path;
        std::array args{Path{"fixture"}.native(), Path{mode}.native(), Path{"--profile"}.native(),
                        Path{"demo.fixture"}.native()};
        std::array pointers{args[0].data(), args[1].data(), args[2].data(), args[3].data()};
        return host::RunHost(mode == "list" ? 2 : 4, pointers.data(), {&profile, 1});
    }
    else
    {
        host::Environment owner;
        Check(owner.Start());
        if (mode == "partial")
        {
            // The failed dependent prevents retirement of its prerequisite.
            // Report both outcomes and never claim the base was released.
            const auto result = host::Discovery::Run(owner, profile, Unexpected, nullptr);
            Check(result.Failure == host::EDiscoveryError::Activation &&
                  result.Cleanup == ERemovalReason::DependentPresent &&
                  result.NativeCodeMayHaveRun && !result.UnconfirmedActivationCleanup &&
                  result.ReleasedInstances == 0 && Marker(marker) == "XBAQDDXBA");
            Check(owner.Stop());
            return 0;
        }
        profile.Modules = profile.Modules.last(1);
        if (mode == "failure")
        {
            const auto report = host::Discovery::Run(owner, profile, Observe, nullptr);
            Check(report.Failure == host::EDiscoveryError::None &&
                  report.Cleanup == ERemovalReason::InstanceReleaseFailed &&
                  Marker(marker) == "XBAQDDLDR");
        }
#if defined(UE_DISCOVERY_ALLOCATIONS) || defined(UE_DISCOVERY_TIMING)
        else
        {
            Probe(owner, profile, nullptr);
            const auto request = Take(host::ParseRequest(
                R"({"schema":1,"contribution":{"id":"demo.scalar","version":"1.0.0"},)"
                R"("contract":{"id":"demo.scalar_contract","version":"1.0.0"},)"
                R"("inputs":{"input":{"type":"uint64","value":"41"}},"timeout_ms":60000})"));
            Probe(owner, profile, &request);
            ProbeComposition(profile, definitions);
        }
#else
        else
            Check(false);
#endif
        Check(owner.Stop());
    }
}
