#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <array>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    namespace authority = ue::authority;
    namespace contracts = ue::contract;
    namespace information = ue::information;

    using authority::AuthorityGrant;
    using authority::AuthorityScopeView;
    using authority::CheckAuthority;
    using authority::ProtectedOperation;

    static_assert(!std::is_default_constructible_v<ProtectedOperation>);
    static_assert(!std::is_copy_constructible_v<ProtectedOperation>);
    static_assert(std::is_nothrow_move_constructible_v<ProtectedOperation>);
    static_assert(!std::is_move_assignable_v<ProtectedOperation>);
    static_assert(std::is_default_constructible_v<AuthorityGrant>);
    static_assert(!std::is_copy_constructible_v<AuthorityGrant>);
    static_assert(std::is_nothrow_move_constructible_v<AuthorityGrant>);
    static_assert(!std::is_move_assignable_v<AuthorityGrant>);

    constexpr contracts::SContractDeclarationCoverage CompleteCoverage{
        .Effects = contracts::EDeclarationCoverage::Complete,
        .Authority = contracts::EDeclarationCoverage::Complete};

    struct SProbe
    {
        bool Valid = true;
        bool ZeroError = false;
        bool Throw = false;
        unsigned int Checks = 0;
        unsigned int Calls = 0;
        unsigned int Destroyed = 0;
    };

    struct SResource
    {
        explicit SResource(SProbe& probe) noexcept : Probe(&probe)
        {
        }

        SResource(const SResource&) = delete;
        SResource(SResource&&) = delete;
        SResource& operator=(const SResource&) = delete;
        SResource& operator=(SResource&&) = delete;

        ~SResource()
        {
            ++Probe->Destroyed;
        }

        SProbe* Probe;
    };

    ue::TResult<void> CheckResource(const SResource& resource)
    {
        auto& probe = *resource.Probe;
        ++probe.Checks;

        if (probe.Throw)
        {
            throw std::runtime_error{"Target observation failure"};
        }

        if (probe.ZeroError)
        {
            return std::unexpected(std::error_code{});
        }

        if (!probe.Valid)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    ue::TResult<void> ExecuteResource(SResource& resource, const int& request, long& response)
    {
        ++resource.Probe->Calls;
        response = request;
        return {};
    }

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType>
    bool HasError(const ue::TResult<ValueType>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    contracts::ContractProperty Property(std::string_view id, contracts::EContractPropertyKind kind)
    {
        return contracts::ContractProperty::Create(
                   information::ContractPropertyId::Parse(id).value(), kind)
            .value();
    }

    struct SFixture
    {
        contracts::ContractDescriptor Descriptor =
            contracts::ContractDescriptor::Create(
                information::ContractId::Parse("test.protected_operation").value(), {1, 0, 0})
                .value();

        contracts::ContractDeclarations Declarations =
            contracts::ContractDeclarations::Create(
                Descriptor,
                {Property("test.effect.read", contracts::EContractPropertyKind::Effect),
                 Property("test.authority.read",
                          contracts::EContractPropertyKind::AuthorityRequirement),
                 Property("test.authority.resource",
                          contracts::EContractPropertyKind::AuthorityRequirement)},
                CompleteCoverage)
                .value();

        const contracts::ContractProperty& Effect() const
        {
            return Declarations.Properties()[0];
        }

        const contracts::ContractProperty& Requirement() const
        {
            return Declarations.Properties()[1];
        }

        const contracts::ContractProperty& OtherRequirement() const
        {
            return Declarations.Properties()[2];
        }
    };

    ue::TResult<ProtectedOperation> MakeOperation(const SFixture& fixture, SProbe& probe)
    {
        return ProtectedOperation::Create<SResource, int, long, CheckResource, ExecuteResource>(
            fixture.Declarations, fixture.Effect(), information::Value::Make<SResource>(probe));
    }

    bool TestCreation()
    {
        const SFixture fixture;
        const SFixture foreign;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe);

        if (!Check(operation && operation->Declarations() == &fixture.Declarations &&
                       operation->Effect() == &fixture.Effect() && operation->CheckAssociations() &&
                       probe.Checks == 1 && probe.Calls == 0,
                   "Creation binds the exact effect and observes but does not execute the target"))
        {
            return false;
        }

        const auto copiedEffect = fixture.Effect();
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        const auto wrongTarget =
            ProtectedOperation::Create<SResource, int, long, CheckResource, ExecuteResource>(
                fixture.Declarations, fixture.Effect(), information::Value::Make<int>(1));
        const auto wrongCopy =
            ProtectedOperation::Create<SResource, int, long, CheckResource, ExecuteResource>(
                fixture.Declarations, copiedEffect, information::Value::Make<SResource>(probe));
        const auto wrongKind =
            ProtectedOperation::Create<SResource, int, long, CheckResource, ExecuteResource>(
                fixture.Declarations, fixture.Requirement(),
                information::Value::Make<SResource>(probe));
        const auto wrongDeclaration =
            ProtectedOperation::Create<SResource, int, long, CheckResource, ExecuteResource>(
                fixture.Declarations, foreign.Effect(), information::Value::Make<SResource>(probe));

        return Check(HasError(wrongTarget, invalid) && HasError(wrongCopy, invalid) &&
                         HasError(wrongKind, invalid) && HasError(wrongDeclaration, invalid) &&
                         probe.Checks == 1 && probe.Calls == 0 && probe.Destroyed == 3,
                     "Wrong target type, copied, foreign and wrong-kind effects are refused "
                     "without callbacks");
    }

    bool TestIssuance()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        const auto copy = fixture.Requirement();
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        if (!Check(HasError(AuthorityGrant::Issue(operation, copy), invalid) &&
                       HasError(AuthorityGrant::Issue(operation, fixture.Effect()), invalid) &&
                       probe.Checks == 1,
                   "Issuance requires an exact authority requirement"))
        {
            return false;
        }

        probe.Valid = false;

        if (!Check(HasError(AuthorityGrant::Issue(operation, fixture.Requirement()),
                            std::make_error_code(std::errc::permission_denied)),
                   "Issuance refuses an invalid target"))
        {
            return false;
        }

        probe.Valid = true;
        const auto grant = AuthorityGrant::Issue(operation, fixture.Requirement());

        return Check(grant && grant->HasValue() &&
                         grant->Matches(operation, fixture.Requirement()) && probe.Checks == 3 &&
                         probe.Calls == 0,
                     "Explicit trusted issuance establishes the exact held grant");
    }

    bool TestScope()
    {
        const SFixture fixture;
        SProbe firstProbe;
        SProbe secondProbe;
        auto first = MakeOperation(fixture, firstProbe).value();
        auto second = MakeOperation(fixture, secondProbe).value();
        const AuthorityGrant absent;
        const auto grant = AuthorityGrant::Issue(first, fixture.Requirement()).value();
        const std::array scope{std::cref(absent), std::cref(grant), std::cref(grant)};
        const auto denied = std::make_error_code(std::errc::permission_denied);

        if (!Check(!absent.HasValue() &&
                       HasError(CheckAuthority(first, fixture.Requirement(), {}), denied) &&
                       HasError(CheckAuthority(first, fixture.OtherRequirement(), scope), denied) &&
                       HasError(CheckAuthority(second, fixture.Requirement(), scope), denied) &&
                       firstProbe.Checks == 2 && secondProbe.Checks == 1,
                   "Absent and wrong grants do not inspect or authorize another target"))
        {
            return false;
        }

        return Check(CheckAuthority(first, fixture.Requirement(), scope) &&
                         firstProbe.Checks == 3 && firstProbe.Calls == 0 && secondProbe.Calls == 0,
                     "Matching explicit grant is sufficient for the checked requirement");
    }

    bool TestGrantMove()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        auto grant = AuthorityGrant::Issue(operation, fixture.Requirement()).value();
        const std::array oldScope{std::cref(grant)};
        const auto moved = std::move(grant);
        const std::array newScope{std::cref(moved)};

        return Check(!grant.HasValue() && moved.HasValue() &&
                         HasError(CheckAuthority(operation, fixture.Requirement(), oldScope),
                                  std::make_error_code(std::errc::permission_denied)) &&
                         CheckAuthority(operation, fixture.Requirement(), newScope),
                     "Move transfers held authority without duplicating it");
    }

    bool TestAssociationMove()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        const auto grant = AuthorityGrant::Issue(operation, fixture.Requirement()).value();
        const std::array scope{std::cref(grant)};
        auto moved = std::move(operation);

        if (!Check(operation.Effect() == nullptr && operation.Declarations() == nullptr &&
                       HasError(CheckAuthority(operation, fixture.Requirement(), scope),
                                ue::make_error_code(ue::EErrorCode::InvalidState)) &&
                       HasError(CheckAuthority(moved, fixture.Requirement(), scope),
                                std::make_error_code(std::errc::permission_denied)),
                   "Grants do not follow a moved operation association"))
        {
            return false;
        }

        const auto newGrant = AuthorityGrant::Issue(moved, fixture.Requirement()).value();
        const std::array newScope{std::cref(newGrant)};

        return Check(CheckAuthority(moved, fixture.Requirement(), newScope) &&
                         probe.Destroyed == 0 && probe.Calls == 0,
                     "Explicit issuance for the new association is required");
    }

    bool TestRequest()
    {
        const SFixture fixture;
        SProbe probe;
        const auto operation = MakeOperation(fixture, probe).value();
        int request = 7;
        long response = -1;
        double wrong = 0.0;
        const auto input = information::ValueView::Borrow(request);
        const auto output = information::MutableValueView::Borrow(response);
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(
            operation.CheckRequest(input, output) &&
                HasError(operation.CheckRequest({}, output), invalid) &&
                HasError(operation.CheckRequest(input, {}), invalid) &&
                HasError(operation.CheckRequest(information::ValueView::Borrow(wrong), output),
                         invalid) &&
                HasError(
                    operation.CheckRequest(input, information::MutableValueView::Borrow(wrong)),
                    invalid) &&
                probe.Checks == 1 && probe.Calls == 0 && response == -1,
            "Pure request checking uses exact native types and never executes the effect");
    }

    bool TestLiveTarget()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        const auto grant = AuthorityGrant::Issue(operation, fixture.Requirement()).value();
        const std::array scope{std::cref(grant)};
        probe.Valid = false;
        const auto denied = std::make_error_code(std::errc::permission_denied);

        if (!Check(HasError(CheckAuthority(operation, fixture.Requirement(), scope), denied) &&
                       probe.Checks == 3,
                   "A held grant does not override current target invalidity"))
        {
            return false;
        }

        probe.ZeroError = true;

        if (!Check(HasError(CheckAuthority(operation, fixture.Requirement(), scope),
                            ue::make_error_code(ue::EErrorCode::InvalidState)),
                   "A zero-valued failure is invalid"))
        {
            return false;
        }

        probe.ZeroError = false;
        probe.Throw = true;
        bool threw = false;

        try
        {
            const auto result = CheckAuthority(operation, fixture.Requirement(), scope);

            return Check(false, result ? "Unexpected successful authority check"
                                       : "Expected a target observation exception");
        }
        catch (const std::runtime_error&)
        {
            threw = true;
        }

        probe.Throw = false;
        probe.Valid = true;

        return Check(threw && CheckAuthority(operation, fixture.Requirement(), scope) &&
                         probe.Checks == 6 && probe.Calls == 0,
                     "Target exceptions propagate and subsequent checks observe current state");
    }

    bool TestLiveDeclarations()
    {
        SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        const auto grant = AuthorityGrant::Issue(operation, fixture.Requirement()).value();
        const std::array scope{std::cref(grant)};
        const auto& requirement = fixture.Requirement();
        const auto moved = std::move(fixture.Declarations);

        return Check(moved.HasValue() &&
                         HasError(CheckAuthority(operation, requirement, scope),
                                  ue::make_error_code(ue::EErrorCode::InvalidState)) &&
                         probe.Checks == 2 && probe.Calls == 0,
                     "Invalidated declarations fail before target observation");
    }

    bool TestCleanup()
    {
        const SFixture fixture;
        SProbe probe;
        probe.Valid = false;

        if (!Check(HasError(MakeOperation(fixture, probe),
                            std::make_error_code(std::errc::permission_denied)) &&
                       probe.Destroyed == 1,
                   "Refused creation destroys the owned target"))
        {
            return false;
        }

        probe.Valid = true;
        probe.Throw = true;
        bool threw = false;

        try
        {
            const auto result = MakeOperation(fixture, probe);

            return Check(false, result ? "Unexpected successful creation"
                                       : "Expected a creation exception");
        }
        catch (const std::runtime_error&)
        {
            threw = true;
        }

        if (!Check(threw && probe.Destroyed == 2, "Exceptional creation cleans up the target"))
        {
            return false;
        }

        probe.Throw = false;

        {
            const auto operation = MakeOperation(fixture, probe).value();

            if (!Check(operation.CheckAssociations().has_value() && probe.Destroyed == 2,
                       "Successful association owns its target"))
            {
                return false;
            }
        }

        return Check(probe.Destroyed == 3 && probe.Calls == 0,
                     "Owned target destroyed exactly once");
    }
} // namespace

int main()
{
    const std::array results{TestCreation(),   TestIssuance(),         TestScope(),
                             TestGrantMove(),  TestAssociationMove(),  TestRequest(),
                             TestLiveTarget(), TestLiveDeclarations(), TestCleanup()};

    for (const bool result : results)
    {
        if (!result)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "ProtectedOperation: size=" << sizeof(ProtectedOperation)
              << ", alignment=" << alignof(ProtectedOperation) << '\n'
              << "AuthorityGrant: size=" << sizeof(AuthorityGrant)
              << ", alignment=" << alignof(AuthorityGrant) << '\n'
              << "AuthorityScopeView: size=" << sizeof(AuthorityScopeView)
              << ", alignment=" << alignof(AuthorityScopeView) << '\n'
              << "Protected authority association tests: OK\n";

    return EXIT_SUCCESS;
}
