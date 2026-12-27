#pragma once

// Test-only, direct V1 reference for one producer and two observations.
// The measured operation includes planning, protected preparation, loading,
// activation, publication, owned rows, withdrawal and instance release.
namespace
{
    void Reference(const host::SProfile& profile, const host::SRequest* request)
    {
        const auto& module = profile.Modules.front();
        const auto& declared = module.Declaration;
        const std::array assessments{
            TrustAssessment::Evaluate(Take(declared.Clone()), module.Evidence, profile.Trust)};
        auto owner =
            std::make_unique<ActivationCoordinator>(Take(DependencyPlan::Resolve(assessments)));
        auto& coordinator = *owner;
        auto prepared = Take(coordinator.PrepareNext(module.Path, profile.EnvironmentPolicy));
        const auto index =
            Take(coordinator.LoadNext(std::move(prepared), *module.Evidence.ObservedMetadata,
                                      profile.Trust, profile.EnvironmentPolicy));
        Check(coordinator.Activate(index, module.Evidence, profile.Trust, profile.Admission));
        NativePublication publication{coordinator};
        Check(publication.Publish(index, profile.Contracts, module.Evidence, profile.Trust,
                                  profile.Admission));
        Check(publication.Count() == module.Offers.size());
        std::vector<host::SListing> rows;
        std::vector<ContributionLease> leases;
        for (const auto& offer : module.Offers)
        {
            leases.push_back(Take(publication.Acquire(offer.Id, offer.Version)));
            const auto view = leases.back().View();
            Check(view && view->Contract());
            const auto& descriptor = view->Descriptor();
            const auto& contract = view->Contract()->Signature().Descriptor();
            Check(descriptor.Origin() == declared.Id() && descriptor.Kind() == offer.Kind &&
                  &offer.Contract.Signature().Descriptor() == &contract);
            if (!request)
                rows.push_back({std::string(descriptor.Id().Text()), descriptor.Version(),
                                std::string(descriptor.Kind().Text()),
                                std::string(descriptor.Origin()->Text()),
                                std::string(contract.Id().Text()), contract.Version()});
        }
        if (request)
        {
            const auto& offer = module.Offers.front();
            Check(offer.Id == request->Contribution &&
                  VersionsEqual(offer.Version, request->ContributionVersion));
            const auto view = leases.front().View();
            const auto binding = Take(ContributionBinding::Create(offer.Contract, *view));
            const auto& rep = *offer.Contract.Signature().Inputs().front().Representation();
            const std::array inputs{SNamedArgument{
                "input", Take(SemanticValueView::Bind(rep, ValueView::Borrow(request->Input)))}};
            Check(profile.Invocation.Admit(offer, request->Input, profile.Invocation.Context));
            Check(OutputIs(publication.Invoke(binding, inputs, module.Evidence, profile.Trust,
                                              profile.Admission, InvokePolicy),
                           42));
        }
        else
            Check(rows.size() == 2 && rows[0].Id == "demo.scalar" &&
                  rows[1].Id == "demo.protected");
        NativeLifetime lifetime{coordinator};
        Check(lifetime.Quiesce(index, module.Evidence, profile.Trust, profile.Admission));
        leases.clear();
        const auto receipt =
            Take(lifetime.Finish(index, module.Evidence, profile.Trust, {profile.Admission, {}}));
        Check(receipt.InstanceReleased && receipt.Module == EModuleDisposition::RetainedHostPolicy);
    }

    void Probe(host::Environment& owner, const host::SProfile& profile,
               const host::SRequest* request)
    {
        const auto operation = [&](bool direct)
        {
            if (direct)
                return Reference(profile, request);
            if (request)
            {
                const auto result = host::InvokeRequest(
                    owner, profile, *request,
                    {host::Clock::now() + std::chrono::milliseconds{request->TimeoutMs}});
                Check(result.Code == host::ECode::Ok && result.Output == 42 &&
                      result.ProducerCalled && result.Cleanup == host::ECleanup::Complete);
                return;
            }
            const auto report = host::Discovery::Run(owner, profile, Observe, nullptr);
            Check(report.Failure == host::EDiscoveryError::None && !report.Cleanup &&
                  report.ReleasedInstances == 1 && report.RetainedModules == 1);
        };
#if defined(UE_DISCOVERY_ALLOCATIONS)
        using namespace ue::benchmarks;
        if (!request)
        {
            for (bool targetCoordinator : {false, true})
            {
                SAllocationStats injected;
                if (targetCoordinator)
                    injected.FailOnBytes = sizeof(ActivationCoordinator);
                else
                    injected.FailOnAttempt = 1;
                {
                    AllocationScope scope(injected);
                    const auto refused = host::Discovery::Run(owner, profile, Unexpected, nullptr);
                    Check(refused.Failure == host::EDiscoveryError::Resources &&
                          !refused.NativeCodeMayHaveRun);
                }
                Check(injected.InjectedFailures == 1 &&
                      injected.Allocations == injected.Deallocations);
            }
            std::cout << "Pre-load allocation failures verified, coordinator bytes="
                      << sizeof(ActivationCoordinator) << '\n';
        }
        for (bool direct : {true, false})
        {
            SAllocationStats stats;
            {
                AllocationScope scope(stats);
                operation(direct);
            }
            Check(stats.Allocations > 0 && stats.RequestedBytes > 0);
            std::cout << (direct ? "direct" : "host") << (request ? " invoke" : "")
                      << " C++ allocations=" << stats.Allocations
                      << " requested bytes=" << stats.RequestedBytes << '\n';
        }
#else
        for (bool direct : {true, false})
            operation(direct);
        std::array<std::array<std::int64_t, 15>, 2> samples{};
        for (std::size_t i = 0; i < samples[0].size(); ++i)
        {
            for (std::size_t j = 0; j < 2; ++j)
            {
                const auto role = (i + j) % 2;
                const auto begin = std::chrono::steady_clock::now();
                operation(role == 0);
                const auto elapsed = std::chrono::steady_clock::now() - begin;
                samples[role][i] =
                    std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
            }
        }
        for (std::size_t role = 0; role < 2; ++role)
        {
            std::cout << (role == 0 ? "direct" : "host")
                      << (request ? " invoke ns:" : " lifecycle ns:");
            for (const auto value : samples[role])
                std::cout << ' ' << value;
            std::cout << '\n';
        }
#endif
    }
} // namespace
