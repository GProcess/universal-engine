#include "RestrictiveFixture.hpp"

#include <limits>

namespace ue::examples::restrictive
{
    TResult<void> CheckResource(const SResource& resource)
    {
        if (resource.Writes == nullptr || resource.LastValue == nullptr)
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        return {};
    }

    TResult<void> UpdateResource(SResource& resource, const int& request, int& response)
    {
        if (request == std::numeric_limits<int>::max())
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        ++*resource.Writes;
        *resource.LastValue = request;
        response = request + 1;
        return {};
    }

    TResult<auth::ProtectedOperation>
    MakeResourceOperation(const contract::ContractDeclarations& declarations,
                          const contract::ContractProperty& effect, unsigned int& writes,
                          int& lastValue)
    {
        return auth::ProtectedOperation::Create<SResource, int, int, CheckResource, UpdateResource>(
            declarations, effect, information::Value::Make<SResource>(&writes, &lastValue));
    }

    TResult<void> ProtectedTarget(information::ValueView state, contract::ArgumentSequenceView,
                                  invocation::ProtectedEffectAccess& access,
                                  invocation::InvocationOutputWriter&)
    {
        const auto* target = state.TryGet<STargetState>();
        if (target == nullptr || target->Operation == nullptr || target->Calls == nullptr)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        ++*target->Calls;
        if (target->Catalog && target->Point)
        {
            const auto nested = target->Catalog->ResolveAutomatic(*target->Point);
            target->ReentryRefused =
                !nested && nested.error() == std::errc::device_or_resource_busy;
        }
        if (target->Revoke)
            target->Revoke->Revoke().value();
        const int request = target->Request;
        int response = 0;
        const auto result =
            access.Perform(*target->Operation, information::ValueView::Borrow(request),
                           information::MutableValueView::Borrow(response));
        if (target->IgnoreFailure)
            return {};
        if (!result)
            return result;
        if (response != request + 1)
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        return {};
    }

    TResult<void> AdmitTarget(const contributions::ContributionBinding&,
                              const invocation::ProtectedInvocationEndpoint& endpoint,
                              contract::ArgumentSequenceView inputs, auth::AuthorityScopeView,
                              contract::SArgumentValidationPolicy)
    {
        if (!inputs.empty() || endpoint.State().TryGet<STargetState>() == nullptr)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        return {};
    }
} // namespace ue::examples::restrictive
