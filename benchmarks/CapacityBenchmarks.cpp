#include "../app/host/Discovery.hpp"
#include "../app/integrations/CapacityContracts.hpp"
#include "../tests/CapacityTestSupport.hpp"
#if defined(UE_CAPACITY_ALLOCATIONS)
#include "AllocationTracking.hpp"
#endif

#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>

namespace
{
    namespace host = ue::host;
    using namespace ue;
    using namespace ue::information;
    using namespace ue::contract;
    using namespace ue::contributions;
    using namespace ue::invocation;
    using namespace ue::process;
    using namespace ue::host::capacity_test;

    bool AllowCall(const host::SOffer&, std::uint64_t, void*) noexcept
    {
        return true;
    }

    TResult<void> Admit(const ContributionBinding& binding, const InvocationEndpoint& endpoint,
                        ArgumentSequenceView, SArgumentValidationPolicy)
    {
        return endpoint.CheckBinding(binding);
    }

    void Probe(const std::filesystem::path& producer)
    {
        const host::capacity::Definitions definitions;
        auto spec = Specification(producer);
        Gate gate{};
        const SProcessPolicy processPolicy{AdmitProcess, AdmitProcess, AdmitProcess, &spec};
        const SEndpointTransferPolicy transferPolicy{AdmitTransfer, &spec};
        const SSessionPolicy sessionPolicy{AdmitSession, &gate};
        const auto kind = Take(ContributionKindId::Parse("ue.capacity.operation"));
        const std::array offers{
            host::SOffer{Take(ContributionId::Parse("ue.capacity.byte_capacity")),
                         {1, 0, 0},
                         kind,
                         definitions.Capacity},
            host::SOffer{Take(ContributionId::Parse("ue.capacity.record")),
                         {1, 0, 0},
                         kind,
                         definitions.Record}};
        const std::array sources{
            host::SExternalSource{Take(ExtensionId::Parse("ue.capacity.external")),
                                  spec,
                                  offers,
                                  processPolicy,
                                  transferPolicy,
                                  sessionPolicy}};
        const host::SProfile profile{Take(ExtensionId::Parse("ue.capacity.benchmark")),
                                     {},
                                     definitions.Views,
                                     {},
                                     {},
                                     {},
                                     {AllowCall},
                                     {},
                                     sources};
        host::Environment environment;
        Check(environment.Start());
        const auto& offer = offers.front();
        host::SRequest request{offer.Id, offer.Version,
                               offer.Contract.Signature().Descriptor().Id(), {1, 0, 0}, 2, 15000};

        // Same complete session lifecycle, one scalar invocation, output copy,
        // deadline and exact closure. Stable definitions/setup are outside both.
        const auto operation = [&](bool direct, std::uint64_t input)
        {
            gate.Child = 0;
            request.Input = input;
            const host::SDeadline deadline{host::Clock::now() + std::chrono::seconds{15}};
            if (!direct)
            {
                const auto result = host::InvokeRequest(environment, profile, request, deadline,
                                                        host::EOutcomeSchema::Transport);
                Check(result.Code == host::ECode::Ok && result.Output == input * 4096 &&
                      result.External.ConfirmedSuccess == 1 &&
                      result.Cleanup == host::ECleanup::Complete);
                return;
            }
            Check(AllowCall(offer, input, nullptr));
            const SInteractionControl control{{}, deadline.End};
            auto session = Take(ExternalSession::Open(
                Take(PreparedProcess::Prepare(spec, processPolicy)), sources.front().Origin,
                definitions.Views, processPolicy, transferPolicy, sessionPolicy, control));
            Check(session->Entries().size() == offers.size());
            {
                for (const auto& declared : offers)
                {
                    const auto entry = Take(ResolveExplicit(session->Entries(), declared.Id,
                                                            declared.Version, {declared.Contract}));
                    Check(entry.Contribution.Descriptor().Origin() == sources.front().Origin &&
                          entry.Contribution.Descriptor().Kind() == declared.Kind);
                }
                const auto entry = Take(ResolveExplicit(session->Entries(), offer.Id, offer.Version,
                                                        {offer.Contract}));
                const auto binding = Take(ContributionBinding::Create(offer.Contract,
                                                                       entry.Contribution));
                const std::array args{SNamedArgument{
                    "input", Take(SemanticValueView::Bind(definitions.Rep, ValueView::Borrow(input)))}};
                Check(AllowCall(offer, input, nullptr));
                const auto result = session->Invoke(binding, args, sessionPolicy,
                                                    {Admit, nullptr, {true}}, control);
                Check(result);
                const auto* output = result->Find("output");
                Check(output);
                const auto* scalar = output->Value.NativeView().TryGet<std::uint64_t>();
                Check(scalar && *scalar == input * 4096);
            }
            Check(session->Close());
        };
#if defined(UE_CAPACITY_ALLOCATIONS)
        using namespace ue::benchmarks;
        for (bool direct : {true, false})
        {
            SAllocationStats stats;
            {
                AllocationScope scope(stats);
                operation(direct, 2);
            }
            Check(stats.Allocations > 0 && stats.RequestedBytes > 0);
            std::cout << (direct ? "direct" : "host") << " capacity C++ allocations="
                      << stats.Allocations << " requested bytes=" << stats.RequestedBytes << '\n';
        }
        SAllocationStats failure;
        failure.FailOnAttempt = 1;
        gate.Child = 0;
        host::SOutcome refused{host::ECode::Ok, host::EPhase::Complete};
        {
            AllocationScope scope(failure);
            refused = host::InvokeRequest(environment, profile, request,
                                          {host::Clock::now() + std::chrono::seconds{15}},
                                          host::EOutcomeSchema::Transport);
        }
        Check(failure.InjectedFailures == 1 && failure.Allocations == failure.Deallocations &&
              refused.Code != host::ECode::Ok && !refused.Output && gate.Child == 0 &&
              !refused.ExternalCodeMayHaveRun);
        std::cout << "Capacity prelaunch allocation failure verified\n";
#else
        for (bool direct : {true, false})
            operation(direct, 2);
        std::array<std::array<std::int64_t, 15>, 2> samples{};
        for (std::size_t i = 0; i < samples[0].size(); ++i)
        {
            for (std::size_t j = 0; j < 2; ++j)
            {
                const auto role = (i + j) % 2;
                const auto begin = host::Clock::now();
                operation(role == 0, i % 3 == 0 ? 0 : (i % 3 == 1 ? 2 : 1048576));
                samples[role][i] = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                       host::Clock::now() - begin)
                                       .count();
            }
        }
        for (std::size_t role = 0; role < 2; ++role)
        {
            std::cout << (role == 0 ? "direct" : "host") << " capacity lifecycle ns:";
            for (const auto sample : samples[role])
                std::cout << ' ' << sample;
            std::cout << '\n';
        }
#endif
        Check(environment.Stop());
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Check(argc == 2);
    Probe(std::filesystem::absolute(std::filesystem::path{argv[1]}));
}
