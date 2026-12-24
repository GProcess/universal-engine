#include "RestrictivePolicy.hpp"

#include <stdexcept>

namespace ue::examples::restrictive
{
    TResult<void> Select(information::ValueView state, contract::ArgumentSequenceView inputs,
                         invocation::InvocationOutputWriter& writer)
    {
        const auto* policy = state.TryGet<SPolicyState>();
        const auto* request =
            inputs.size() == 1
                ? inputs.front().Value.NativeView().TryGet<extension::SAuthorityPolicyRequest>()
                : nullptr;
        if (policy == nullptr || request == nullptr)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        ++policy->Calls;
        if (policy->Mode == EMode::Fail)
            return std::unexpected(std::make_error_code(std::errc::io_error));
        if (policy->Mode == EMode::Throw)
            throw std::runtime_error("policy exception");

        extension::AuthoritySelection selection;
        if (policy->Mode == EMode::Duplicate)
            selection = {0, 0};
        else if (policy->Mode == EMode::Outside)
            selection = {request->Grants.size()};
        else if (policy->Mode == EMode::Foreign || policy->Mode == EMode::Expired)
            selection = {1};
        else if (policy->Mode == EMode::Oversized)
            selection.resize(extension::MaxPolicyScope + 1);
        else if (request->Context == "interactive" &&
                 request->Target == "example.restrict.target" &&
                 request->Contract == "example.restrict.contract")
        {
            for (const auto& grant : request->Grants)
            {
                if (!grant.Applicable || !grant.Requirement ||
                    *grant.Requirement >= request->Requirements.size())
                    continue;
                const auto& requirement = request->Requirements[*grant.Requirement];
                if (requirement.Effect == "example.resource.update" &&
                    requirement.Requirement == "example.resource.write")
                {
                    selection.push_back(grant.Index);
                    break;
                }
            }
        }
        auto owned = information::SemanticValue::Bind(
            *policy->Representation,
            information::Value::Make<extension::AuthoritySelection>(std::move(selection)));
        if (!owned)
            return std::unexpected(owned.error());
        return writer.Add("selection", std::move(*owned));
    }
} // namespace ue::examples::restrictive
