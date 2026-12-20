#include "AllocationTracking.hpp"

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationEndpoint.hpp>
#include <ue/invocation/InvocationOutputs.hpp>

#include <cstdint>
#include <cstdlib>
#include <expected>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <new>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    using ue::benchmarks::AllocationScope;
    using ue::benchmarks::SAllocationStats;

    constexpr contracts::SContractDeclarationCoverage CompleteCoverage{
        .Effects = contracts::EDeclarationCoverage::Complete,
        .Authority = contracts::EDeclarationCoverage::Complete};

    struct SProbe
    {
        const information::NativeRepresentation* Representation;
        bool CatchWriterFailure;
        mutable unsigned int Calls = 0;
        mutable unsigned int Constructed = 0;
        mutable unsigned int Destroyed = 0;
        mutable bool Caught = false;
    };

    struct SResource
    {
        explicit SResource(const SProbe& probe) noexcept : Probe(&probe)
        {
            ++Probe->Constructed;
        }

        SResource(const SResource&) = delete;
        SResource(SResource&&) = delete;
        SResource& operator=(const SResource&) = delete;
        SResource& operator=(SResource&&) = delete;

        ~SResource()
        {
            ++Probe->Destroyed;
        }

        const SProbe* Probe;
    };

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    ue::TResult<void> Execute(information::ValueView state, contracts::ArgumentSequenceView,
                              invocation::InvocationOutputWriter& writer)
    {
        const auto* probe = state.TryGet<SProbe>();

        if (probe == nullptr)
        {
            return std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));
        }

        ue::benchmarks::RecordInvocationEntry(probe->Calls);

        for (const std::string_view name : {"first", "second"})
        {
            // Payload construction is deliberately outside the writer catch boundary.
            auto value = information::SemanticValue::Bind(
                *probe->Representation, information::Value::Make<SResource>(*probe));

            if (!value)
            {
                return std::unexpected(value.error());
            }

            try
            {
                if (const auto added = writer.Add(name, std::move(*value)); !added)
                {
                    return added;
                }
            }
            catch (const std::bad_alloc&)
            {
                if (!probe->CatchWriterFailure)
                {
                    throw;
                }

                probe->Caught = true;

                const auto sticky = writer.Add(name, {});

                if (sticky || sticky.error() != std::make_error_code(std::errc::not_enough_memory))
                {
                    return std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));
                }

                // A caught writer failure must still prevent successful publication.
                return {};
            }
        }

        return {};
    }

    ue::TResult<void> Admit(const contributions::ContributionBinding& binding,
                            const invocation::InvocationEndpoint& endpoint,
                            contracts::ArgumentSequenceView inputs,
                            contracts::SArgumentValidationPolicy)
    {
        if (endpoint.State().TryGet<SProbe>() == nullptr || !inputs.empty() ||
            &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    information::RepresentationDescriptor MakeRepresentationDescriptor()
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("audit.invocation").value(), {1, 0, 0})
                .value();

        return information::RepresentationDescriptor::Create(
                   information::RepresentationId::Parse("audit.invocation.native").value(),
                   {1, 0, 0}, semantic)
            .value();
    }

    struct SFixture
    {
        information::NativeRepresentation Representation =
            information::NativeRepresentation::Create<SResource>(MakeRepresentationDescriptor())
                .value();
        contracts::ContractSignature Signature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    information::ContractId::Parse("audit.invocation").value(), {1, 0, 0})
                    .value(),
                {},
                {contracts::InformationRequirement::Create(
                     "first", Representation, contracts::EInformationPresence::Required)
                     .value(),
                 contracts::InformationRequirement::Create(
                     "second", Representation, contracts::EInformationPresence::Required)
                     .value()})
                .value();
        contracts::ContractDeclarations Declarations =
            contracts::ContractDeclarations::Create(Signature.Descriptor(), {}, CompleteCoverage)
                .value();
        contracts::ContractView Contract =
            contracts::ContractView::Create(Signature, {.Declarations = std::cref(Declarations)})
                .value();
        contributions::ContributionDescriptor Descriptor =
            contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("audit.invocation.native").value(), {1, 0, 0},
                information::ContributionKindId::Parse("audit.native").value())
                .value();
        contributions::ContributionView Contribution =
            contributions::ContributionView::Create(Descriptor, Contract).value();
        contributions::ContributionBinding Binding =
            contributions::ContributionBinding::Create(Contract, Contribution).value();
    };

    bool RunAttempt(const SFixture& fixture, std::uint64_t failOnAttempt, bool catchWriterFailure,
                    SAllocationStats& stats, bool& writerCaught)
    {
        const SProbe probe{&fixture.Representation, catchWriterFailure};
        const auto endpoint =
            invocation::InvocationEndpoint::Create(fixture.Contribution, Execute,
                                                   information::ValueView::Borrow(probe))
                .value();
        stats = {};
        stats.FailOnAttempt = failOnAttempt;
        bool threw = false;
        bool succeeded = false;
        bool stickyFailure = false;

        {
            const AllocationScope scope{stats};

            try
            {
                const auto result =
                    invocation::Invoke(fixture.Binding, endpoint, {}, {.Admit = Admit});

                if (result)
                {
                    succeeded = result->Arguments().size() == 2 &&
                                result->Find("first") != nullptr &&
                                result->Find("second") != nullptr;
                }
                else
                {
                    stickyFailure =
                        result.error().Phase == invocation::EInvocationPhase::OutputConstruction &&
                        result.error().Error ==
                            std::make_error_code(std::errc::not_enough_memory) &&
                        result.error().BehaviorCalled();
                }
            }
            catch (const std::bad_alloc&)
            {
                threw = true;
            }
        }

        writerCaught = probe.Caught;

        std::cout << "Audit attempt: " << failOnAttempt << ", catch writer: " << catchWriterFailure
                  << ", calls: " << probe.Calls << ", caught: " << writerCaught
                  << ", threw: " << threw << ", succeeded: " << succeeded
                  << ", sticky failure: " << stickyFailure << ", constructed: " << probe.Constructed
                  << ", destroyed: " << probe.Destroyed << ", attempts: " << stats.Attempts
                  << ", allocations: " << stats.Allocations
                  << ", deallocations: " << stats.Deallocations
                  << ", requested bytes: " << stats.RequestedBytes << '\n';

        const bool called = Check(probe.Calls == 1, "Exactly one behavior call");
        const bool destroyed =
            Check(probe.Constructed == probe.Destroyed, "All constructed resources destroyed");
        const bool balanced = Check(stats.Allocations == stats.Deallocations,
                                    "Tracked allocations and deallocations balanced");

        if (!called || !destroyed || !balanced)
        {
            return false;
        }

        if (failOnAttempt == 0)
        {
            return Check(succeeded && !threw && !stickyFailure && !writerCaught &&
                             probe.Constructed == 2 && stats.Attempts == stats.Allocations &&
                             stats.Attempts >= 3,
                         "Baseline constructs and releases two required outputs");
        }

        const bool outcome =
            writerCaught ? catchWriterFailure && stickyFailure && !threw : threw && !stickyFailure;

        return Check(!succeeded && outcome && stats.Attempts == failOnAttempt &&
                         stats.Allocations == failOnAttempt - 1,
                     "Injected failure propagates or remains sticky without publication");
    }
} // namespace

int main()
{
    const SFixture fixture;
    SAllocationStats baseline{};
    bool caught = false;

    if (!RunAttempt(fixture, 0, false, baseline, caught))
    {
        return EXIT_FAILURE;
    }

    std::cout << "Baseline allocation attempts: " << baseline.Attempts << '\n'
              << "Baseline requested bytes: " << baseline.RequestedBytes << '\n';

    std::uint64_t caughtCount = 0;

    for (const bool catchWriterFailure : {false, true})
    {
        for (std::uint64_t attempt = 1; attempt <= baseline.Attempts; ++attempt)
        {
            SAllocationStats stats{};

            if (!RunAttempt(fixture, attempt, catchWriterFailure, stats, caught))
            {
                return EXIT_FAILURE;
            }

            if (caught)
            {
                ++caughtCount;
            }
        }
    }

    if (!Check(caughtCount >= 2 && caughtCount < baseline.Attempts,
               "Exercise both caught writer failures and propagated payload failures"))
    {
        return EXIT_FAILURE;
    }

    std::cout << "Injected failures: " << baseline.Attempts * 2 << '\n'
              << "Caught writer failures: " << caughtCount << '\n'
              << "Invocation allocation failure audit: OK\n";

    return EXIT_SUCCESS;
}
