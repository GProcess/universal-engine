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
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <optional>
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
    static_assert(std::is_default_constructible_v<authority::AuthorityRevoker>);
    static_assert(!std::is_copy_constructible_v<authority::AuthorityRevoker>);
    static_assert(std::is_nothrow_move_constructible_v<authority::AuthorityRevoker>);
    static_assert(!std::is_move_assignable_v<authority::AuthorityRevoker>);
    static_assert(!std::is_copy_constructible_v<authority::SControlledAuthority>);
    static_assert(std::is_nothrow_move_constructible_v<authority::SControlledAuthority>);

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
        authority::AuthorityRevoker* RevokeOnCheck = nullptr;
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

        if (probe.RevokeOnCheck != nullptr)
        {
            if (const auto revoked = probe.RevokeOnCheck->Revoke(); !revoked)
            {
                return revoked;
            }
        }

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

    bool TestControlledIssuance()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        const auto copiedRequirement = fixture.Requirement();
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        const auto denied = std::make_error_code(std::errc::permission_denied);

        if (!Check(HasError(authority::SControlledAuthority::Issue(operation, copiedRequirement),
                            invalid) &&
                       probe.Checks == 1,
                   "Controlled issuance rejects copied requirements before observation"))
        {
            return false;
        }

        probe.Valid = false;

        if (!Check(
                HasError(authority::SControlledAuthority::Issue(operation, fixture.Requirement()),
                         denied),
                "Controlled issuance cannot establish authority for an invalid target"))
        {
            return false;
        }

        probe.Valid = true;
        auto controlled =
            authority::SControlledAuthority::Issue(operation, fixture.Requirement()).value();
        const std::array scope{std::cref(controlled.Grant)};
        const auto checks = probe.Checks;

        if (!Check(controlled.Grant.HasValue() && controlled.Revoker.HasValue() &&
                       controlled.Grant.Matches(operation, fixture.Requirement()) &&
                       controlled.Grant.IsApplicable(operation, fixture.Requirement()) &&
                       !controlled.Grant.IsApplicable(operation, fixture.OtherRequirement()) &&
                       CheckAuthority(operation, fixture.Requirement(), scope) &&
                       probe.Checks == checks + 1,
                   "Controlled issuance establishes exact usable authority"))
        {
            return false;
        }

        const auto before = probe.Checks;

        return Check(
            controlled.Revoker.Revoke() && controlled.Revoker.Revoke() &&
                controlled.Grant.HasValue() && controlled.Revoker.HasValue() &&
                controlled.Grant.Matches(operation, fixture.Requirement()) &&
                !controlled.Grant.IsApplicable(operation, fixture.Requirement()) &&
                HasError(CheckAuthority(operation, fixture.Requirement(), scope), denied) &&
                probe.Checks == before && probe.Calls == 0 && probe.Destroyed == 0,
            "Revocation is idempotent and preserves identity without usable authority");
    }

    bool TestIndependentAuthority()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        auto first =
            authority::SControlledAuthority::Issue(operation, fixture.Requirement()).value();
        auto second =
            authority::SControlledAuthority::Issue(operation, fixture.Requirement()).value();
        const auto direct = AuthorityGrant::Issue(operation, fixture.Requirement()).value();
        const std::array firstScope{std::cref(first.Grant)};
        const std::array alternatives{std::cref(first.Grant), std::cref(second.Grant)};
        const std::array directScope{std::cref(first.Grant), std::cref(second.Grant),
                                     std::cref(direct)};
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto before = probe.Checks;

        return Check(
            first.Revoker.Revoke() &&
                HasError(CheckAuthority(operation, fixture.Requirement(), firstScope), denied) &&
                probe.Checks == before &&
                CheckAuthority(operation, fixture.Requirement(), alternatives) &&
                second.Revoker.Revoke() &&
                HasError(CheckAuthority(operation, fixture.Requirement(), alternatives), denied) &&
                probe.Checks == before + 1 &&
                CheckAuthority(operation, fixture.Requirement(), directScope) &&
                probe.Checks == before + 2 && probe.Calls == 0,
            "Revoked candidates do not invalidate independently issued authority");
    }

    bool TestControlledLifetime()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        auto issued =
            authority::SControlledAuthority::Issue(operation, fixture.Requirement()).value();

        const std::array oldScope{std::cref(issued.Grant)};
        const auto movedGrant = std::move(issued.Grant);
        auto movedRevoker = std::move(issued.Revoker);
        const std::array newScope{std::cref(movedGrant)};
        authority::AuthorityRevoker absent;
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);

        if (!Check(
                !issued.Grant.HasValue() && !issued.Revoker.HasValue() &&
                    HasError(absent.Revoke(), invalid) &&
                    HasError(issued.Revoker.Revoke(), invalid) &&
                    HasError(CheckAuthority(operation, fixture.Requirement(), oldScope), denied) &&
                    CheckAuthority(operation, fixture.Requirement(), newScope) &&
                    movedRevoker.Revoke() &&
                    HasError(CheckAuthority(operation, fixture.Requirement(), newScope), denied),
                "Moving grant and revoker transfers their independent capabilities"))
        {
            return false;
        }

        const auto survivingGrant = [&]()
        {
            auto temporary =
                authority::SControlledAuthority::Issue(operation, fixture.Requirement()).value();
            return std::move(temporary.Grant);
        }();

        auto survivingRevoker = [&]()
        {
            auto temporary =
                authority::SControlledAuthority::Issue(operation, fixture.Requirement()).value();
            return std::move(temporary.Revoker);
        }();

        const std::array survivingScope{std::cref(survivingGrant)};

        return Check(CheckAuthority(operation, fixture.Requirement(), survivingScope) &&
                         survivingRevoker.Revoke() && probe.Destroyed == 0 && probe.Calls == 0,
                     "Dropping either capability does not revoke or destroy the protected target");
    }

    bool TestRevocationDuringObservation()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        auto controlled =
            authority::SControlledAuthority::Issue(operation, fixture.Requirement()).value();
        const std::array scope{std::cref(controlled.Grant)};
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto before = probe.Checks;

        probe.RevokeOnCheck = &controlled.Revoker;

        const auto refused = CheckAuthority(operation, fixture.Requirement(), scope);
        probe.RevokeOnCheck = nullptr;

        return Check(
            HasError(refused, denied) && probe.Checks == before + 1 &&
                HasError(CheckAuthority(operation, fixture.Requirement(), scope), denied) &&
                probe.Checks == before + 1 && probe.Calls == 0,
            "A successful target observation cannot hide reentrant revocation");
    }

    bool TestDelegationDepth()
    {
        const SFixture fixture;
        SProbe probe;
        SProbe otherProbe;
        auto operation = MakeOperation(fixture, probe).value();
        auto other = MakeOperation(fixture, otherProbe).value();
        const AuthorityGrant absent;
        const auto direct = AuthorityGrant::Issue(operation, fixture.Requirement()).value();
        auto limited =
            authority::SControlledAuthority::Issue(operation, fixture.Requirement()).value();
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        const auto before = probe.Checks;

        if (!Check(HasError(authority::SControlledAuthority::Issue(
                                operation, fixture.Requirement(),
                                {.DelegationDepth = authority::MaxAuthorityDelegationDepth + 1}),
                            invalid) &&
                       HasError(authority::SControlledAuthority::Delegate(absent), denied) &&
                       HasError(authority::SControlledAuthority::Delegate(direct), denied) &&
                       HasError(authority::SControlledAuthority::Delegate(limited.Grant), denied) &&
                       !direct.Restrictions() && limited.Grant.Restrictions() &&
                       limited.Grant.Restrictions()->DelegationDepth == 0 && probe.Checks == before,
                   "Direct and zero-depth grants cannot delegate; oversized roots are rejected"))
        {
            return false;
        }

        auto root = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                           {.DelegationDepth = 2})
                        .value();
        const auto issuedChecks = probe.Checks;
        auto child =
            authority::SControlledAuthority::Delegate(root.Grant, {.DelegationDepth = 1}).value();
        auto sibling = authority::SControlledAuthority::Delegate(root.Grant).value();
        auto leaf = authority::SControlledAuthority::Delegate(child.Grant).value();

        return Check(
            root.Grant.Restrictions()->DelegationDepth == 2 &&
                child.Grant.Restrictions()->DelegationDepth == 1 &&
                sibling.Grant.Restrictions()->DelegationDepth == 0 &&
                leaf.Grant.Restrictions()->DelegationDepth == 0 &&
                root.Grant.IsApplicable(operation, fixture.Requirement()) &&
                leaf.Grant.IsApplicable(operation, fixture.Requirement()) &&
                !leaf.Grant.IsApplicable(other, fixture.Requirement()) &&
                !leaf.Grant.IsApplicable(operation, fixture.OtherRequirement()) &&
                HasError(
                    authority::SControlledAuthority::Delegate(root.Grant, {.DelegationDepth = 2}),
                    denied) &&
                HasError(authority::SControlledAuthority::Delegate(leaf.Grant), denied) &&
                HasError(authority::SControlledAuthority::Delegate(sibling.Grant), denied) &&
                probe.Checks == issuedChecks && probe.Calls == 0,
            "Delegation reduces depth without changing the exact association or observing targets");
    }

    bool TestDelegatedRevocation()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        auto root = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                           {.DelegationDepth = 2})
                        .value();
        auto child =
            authority::SControlledAuthority::Delegate(root.Grant, {.DelegationDepth = 1}).value();
        auto sibling = authority::SControlledAuthority::Delegate(root.Grant).value();
        auto leaf = authority::SControlledAuthority::Delegate(child.Grant).value();

        const std::array descendants{std::cref(child.Grant), std::cref(leaf.Grant)};
        const std::array alternatives{std::cref(child.Grant), std::cref(leaf.Grant),
                                      std::cref(sibling.Grant)};
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto before = probe.Checks;

        if (!Check(child.Revoker.Revoke() && child.Revoker.Revoke() &&
                       root.Grant.IsApplicable(operation, fixture.Requirement()) &&
                       sibling.Grant.IsApplicable(operation, fixture.Requirement()) &&
                       leaf.Grant.HasValue() &&
                       leaf.Grant.Matches(operation, fixture.Requirement()) &&
                       !leaf.Grant.IsApplicable(operation, fixture.Requirement()) &&
                       HasError(authority::SControlledAuthority::Delegate(child.Grant), denied) &&
                       HasError(CheckAuthority(operation, fixture.Requirement(), descendants),
                                denied) &&
                       probe.Checks == before &&
                       CheckAuthority(operation, fixture.Requirement(), alternatives),
                   "Revocation affects a subtree but not independent sibling authority"))
        {
            return false;
        }

        return Check(
            root.Revoker.Revoke() &&
                !sibling.Grant.IsApplicable(operation, fixture.Requirement()) &&
                HasError(CheckAuthority(operation, fixture.Requirement(), alternatives), denied) &&
                probe.Checks == before + 1 && probe.Calls == 0,
            "Revoking the root invalidates every surviving descendant");
    }

    bool TestDelegatedLifetime()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();

        auto retained = [&]()
        {
            auto root = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                               {.DelegationDepth = 1})
                            .value();
            auto child = authority::SControlledAuthority::Delegate(root.Grant).value();

            return std::pair{std::move(child), std::move(root.Revoker)};
        }();

        const auto independent = [&]()
        {
            auto root = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                               {.DelegationDepth = 1})
                            .value();
            auto child = authority::SControlledAuthority::Delegate(root.Grant).value();

            return std::move(child.Grant);
        }();

        const std::array retainedScope{std::cref(retained.first.Grant)};
        const std::array independentScope{std::cref(independent)};
        const auto denied = std::make_error_code(std::errc::permission_denied);

        return Check(
            CheckAuthority(operation, fixture.Requirement(), retainedScope) &&
                CheckAuthority(operation, fixture.Requirement(), independentScope) &&
                retained.second.Revoke() &&
                HasError(CheckAuthority(operation, fixture.Requirement(), retainedScope), denied) &&
                CheckAuthority(operation, fixture.Requirement(), independentScope) &&
                probe.Destroyed == 0 && probe.Calls == 0,
            "Children retain ancestor state independently of grant and revoker objects");
    }

    bool TestDelegatedExpiry()
    {
        using Clock = std::chrono::steady_clock;

        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        const auto deadline = Clock::time_point::max() - Clock::duration{2};
        const auto earlier = deadline - Clock::duration{1};
        const auto expired = Clock::time_point::min();
        const auto denied = std::make_error_code(std::errc::permission_denied);

        auto root =
            authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                   {.DelegationDepth = 2, .ExpiresAt = deadline})
                .value();
        auto inherited = authority::SControlledAuthority::Delegate(root.Grant).value();
        auto equal =
            authority::SControlledAuthority::Delegate(root.Grant, {.ExpiresAt = deadline}).value();
        auto restricted = authority::SControlledAuthority::Delegate(
                              root.Grant, {.DelegationDepth = 1, .ExpiresAt = earlier})
                              .value();
        auto leaf = authority::SControlledAuthority::Delegate(restricted.Grant).value();
        auto inactive = authority::SControlledAuthority::Delegate(
                            root.Grant, {.DelegationDepth = 1, .ExpiresAt = expired})
                            .value();
        auto expiredRoot =
            authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                   {.DelegationDepth = 1, .ExpiresAt = expired})
                .value();
        auto unlimited = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                                {.DelegationDepth = 1})
                             .value();
        auto finite =
            authority::SControlledAuthority::Delegate(unlimited.Grant, {.ExpiresAt = deadline})
                .value();
        const std::array expiredScope{std::cref(inactive.Grant), std::cref(expiredRoot.Grant)};
        const std::array alternatives{std::cref(inactive.Grant), std::cref(expiredRoot.Grant),
                                      std::cref(leaf.Grant)};
        const auto before = probe.Checks;

        return Check(
            inherited.Grant.Restrictions()->ExpiresAt == deadline &&
                equal.Grant.Restrictions()->ExpiresAt == deadline &&
                restricted.Grant.Restrictions()->ExpiresAt == earlier &&
                leaf.Grant.Restrictions()->ExpiresAt == earlier &&
                !unlimited.Grant.Restrictions()->ExpiresAt &&
                finite.Grant.Restrictions()->ExpiresAt == deadline &&
                inherited.Grant.IsApplicable(operation, fixture.Requirement()) &&
                equal.Grant.IsApplicable(operation, fixture.Requirement()) &&
                finite.Grant.IsApplicable(operation, fixture.Requirement()) &&
                inactive.Grant.HasValue() &&
                inactive.Grant.Matches(operation, fixture.Requirement()) &&
                !inactive.Grant.IsApplicable(operation, fixture.Requirement()) &&
                !expiredRoot.Grant.IsApplicable(operation, fixture.Requirement()) &&
                HasError(authority::SControlledAuthority::Delegate(
                             root.Grant, {.ExpiresAt = Clock::time_point::max()}),
                         denied) &&
                HasError(authority::SControlledAuthority::Delegate(inactive.Grant), denied) &&
                HasError(authority::SControlledAuthority::Delegate(expiredRoot.Grant), denied) &&
                HasError(CheckAuthority(operation, fixture.Requirement(), expiredScope), denied) &&
                probe.Checks == before &&
                CheckAuthority(operation, fixture.Requirement(), alternatives) &&
                probe.Checks == before + 1 && probe.Calls == 0,
            "Expiry is inherited, attenuated, enforced and never extended");
    }

    bool TestMaximumDelegationChain()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        constexpr auto Maximum = authority::MaxAuthorityDelegationDepth;

        auto root = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                           {.DelegationDepth = Maximum})
                        .value();

        std::optional<authority::SControlledAuthority> current;
        const auto before = probe.Checks;

        for (std::size_t remaining = Maximum; remaining != 0; --remaining)
        {
            const auto& parent = current ? current->Grant : root.Grant;
            auto next = authority::SControlledAuthority::Delegate(
                parent, {.DelegationDepth = remaining - 1});

            if (!Check(next && next->Grant.IsApplicable(operation, fixture.Requirement()),
                       "Every permitted chain edge is applicable"))
            {
                return false;
            }

            current.emplace(std::move(*next));
        }

        const std::array scope{std::cref(current->Grant)};
        const auto denied = std::make_error_code(std::errc::permission_denied);

        return Check(
            current->Grant.Restrictions()->DelegationDepth == 0 &&
                HasError(authority::SControlledAuthority::Delegate(current->Grant), denied) &&
                probe.Checks == before && CheckAuthority(operation, fixture.Requirement(), scope) &&
                root.Revoker.Revoke() &&
                HasError(CheckAuthority(operation, fixture.Requirement(), scope), denied) &&
                probe.Checks == before + 1 && probe.Calls == 0,
            "The maximum bounded chain retains live ancestor checks after object destruction");
    }

    bool TestDelegatedObservation()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        auto root = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                           {.DelegationDepth = 1})
                        .value();
        auto child = authority::SControlledAuthority::Delegate(root.Grant).value();

        const std::array scope{std::cref(child.Grant)};
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto before = probe.Checks;

        probe.RevokeOnCheck = &root.Revoker;
        const auto refused = CheckAuthority(operation, fixture.Requirement(), scope);
        probe.RevokeOnCheck = nullptr;

        return Check(
            HasError(refused, denied) && probe.Checks == before + 1 &&
                HasError(CheckAuthority(operation, fixture.Requirement(), scope), denied) &&
                probe.Checks == before + 1 && probe.Calls == 0,
            "Reentrant ancestor revocation is enforced before use");
    }

    bool TestDelegatedTransferAndAssociation()
    {
        const SFixture fixture;
        SProbe probe;
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);

        {
            auto operation = MakeOperation(fixture, probe).value();
            auto root = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                               {.DelegationDepth = 2})
                            .value();
            const auto leaf = authority::SControlledAuthority::Delegate(root.Grant).value();
            const std::array oldScope{std::cref(root.Grant)};
            const std::array leafScope{std::cref(leaf.Grant)};
            const auto movedGrant = std::move(root.Grant);
            auto movedRevoker = std::move(root.Revoker);
            const auto before = probe.Checks;

            if (!Check(
                    !root.Grant.HasValue() && !root.Grant.Restrictions() &&
                        !root.Revoker.HasValue() && HasError(root.Revoker.Revoke(), invalid) &&
                        HasError(authority::SControlledAuthority::Delegate(root.Grant), denied) &&
                        HasError(CheckAuthority(operation, fixture.Requirement(), oldScope),
                                 denied) &&
                        probe.Checks == before &&
                        CheckAuthority(operation, fixture.Requirement(), leafScope),
                    "Moving a parent capability does not revoke existing descendants"))
            {
                return false;
            }

            const auto newLeaf = authority::SControlledAuthority::Delegate(movedGrant).value();
            const std::array newScope{std::cref(newLeaf.Grant)};
            auto movedOperation = std::move(operation);
            const auto observed = probe.Checks;

            if (!Check(
                    HasError(CheckAuthority(operation, fixture.Requirement(), leafScope),
                             invalid) &&
                        HasError(authority::SControlledAuthority::Delegate(movedGrant), invalid) &&
                        HasError(CheckAuthority(movedOperation, fixture.Requirement(), newScope),
                                 denied) &&
                        probe.Checks == observed && movedRevoker.Revoke() &&
                        !leaf.Grant.IsApplicable(operation, fixture.Requirement()) &&
                        !newLeaf.Grant.IsApplicable(operation, fixture.Requirement()),
                    "Delegated authority never follows a moved operation association"))
            {
                return false;
            }

            const auto independent =
                AuthorityGrant::Issue(movedOperation, fixture.Requirement()).value();
            const std::array independentScope{std::cref(independent)};

            if (!Check(CheckAuthority(movedOperation, fixture.Requirement(), independentScope) &&
                           probe.Destroyed == 0 && probe.Calls == 0,
                       "New explicit issuance is independent of the revoked association"))
            {
                return false;
            }
        }

        return Check(probe.Destroyed == 1 && probe.Calls == 0,
                     "Controlled state ownership does not duplicate target ownership");
    }

    bool TestRevocationObservationFailures()
    {
        const SFixture fixture;
        SProbe probe;
        auto operation = MakeOperation(fixture, probe).value();
        auto first = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                            {.DelegationDepth = 1})
                         .value();
        auto second = authority::SControlledAuthority::Issue(operation, fixture.Requirement(),
                                                             {.DelegationDepth = 1})
                          .value();
        const auto firstChild = authority::SControlledAuthority::Delegate(first.Grant).value();
        const auto secondChild = authority::SControlledAuthority::Delegate(second.Grant).value();
        const std::array firstScope{std::cref(firstChild.Grant)};
        const std::array secondScope{std::cref(secondChild.Grant)};
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto before = probe.Checks;

        probe.RevokeOnCheck = &first.Revoker;
        probe.ZeroError = true;
        const auto failed = CheckAuthority(operation, fixture.Requirement(), firstScope);
        probe.ZeroError = false;
        probe.RevokeOnCheck = nullptr;

        if (!Check(HasError(failed, invalid) &&
                       !firstChild.Grant.IsApplicable(operation, fixture.Requirement()) &&
                       HasError(CheckAuthority(operation, fixture.Requirement(), firstScope),
                                denied) &&
                       probe.Checks == before + 1,
                   "Observation failure retains precedence while revocation remains effective"))
        {
            return false;
        }

        probe.RevokeOnCheck = &second.Revoker;
        probe.Throw = true;
        bool threw = false;

        try
        {
            const auto result = CheckAuthority(operation, fixture.Requirement(), secondScope);

            return Check(false, result ? "Unexpected successful authority check"
                                       : "Expected a target observation exception");
        }
        catch (const std::runtime_error&)
        {
            threw = true;
        }

        probe.Throw = false;
        probe.RevokeOnCheck = nullptr;

        if (!Check(threw && !secondChild.Grant.IsApplicable(operation, fixture.Requirement()) &&
                       HasError(CheckAuthority(operation, fixture.Requirement(), secondScope),
                                denied) &&
                       probe.Checks == before + 2,
                   "An observation exception does not undo revocation"))
        {
            return false;
        }

        const auto independent = AuthorityGrant::Issue(operation, fixture.Requirement()).value();
        const std::array scope{std::cref(independent)};

        return Check(CheckAuthority(operation, fixture.Requirement(), scope) &&
                         probe.Checks == before + 4 && probe.Calls == 0,
                     "An independent grant remains usable after both failures");
    }
} // namespace

int main()
{
    const std::array results{TestCreation(),
                             TestIssuance(),
                             TestScope(),
                             TestGrantMove(),
                             TestAssociationMove(),
                             TestRequest(),
                             TestLiveTarget(),
                             TestLiveDeclarations(),
                             TestCleanup(),
                             TestControlledIssuance(),
                             TestIndependentAuthority(),
                             TestControlledLifetime(),
                             TestRevocationDuringObservation(),
                             TestDelegationDepth(),
                             TestDelegatedRevocation(),
                             TestDelegatedLifetime(),
                             TestDelegatedExpiry(),
                             TestMaximumDelegationChain(),
                             TestDelegatedObservation(),
                             TestDelegatedTransferAndAssociation(),
                             TestRevocationObservationFailures()};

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
              << "AuthorityRevoker: size=" << sizeof(authority::AuthorityRevoker)
              << ", alignment=" << alignof(authority::AuthorityRevoker) << '\n'
              << "SControlledAuthority: size=" << sizeof(authority::SControlledAuthority)
              << ", alignment=" << alignof(authority::SControlledAuthority) << '\n'
              << "SAuthorityRestrictions: size=" << sizeof(authority::SAuthorityRestrictions)
              << ", alignment=" << alignof(authority::SAuthorityRestrictions) << '\n'
              << "AuthorityScopeView: size=" << sizeof(AuthorityScopeView)
              << ", alignment=" << alignof(AuthorityScopeView) << '\n'
              << "Protected authority association tests: OK\n";

    return EXIT_SUCCESS;
}
