#include "../app/host/CompositionPlan.hpp"
#include "../app/host/CompositionRequest.hpp"
#include "../app/host/Configuration.hpp"
#include "../app/host/Request.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const std::string_view input(reinterpret_cast<const char*>(data), size);
    const auto first = ue::host::ParseConfiguration(input);
    const auto second = ue::host::ParseConfiguration(input);

    if (static_cast<bool>(first) != static_cast<bool>(second))
    {
        std::abort();
    }

    if (first)
    {
        if (first->MaxContributions() != second->MaxContributions() ||
            first->MaxContributions() == 0 ||
            first->MaxContributions() > ue::host::MaximumContributions ||
            size > ue::host::MaximumDocumentBytes || input.find('\0') != std::string_view::npos ||
            input.starts_with("\xEF\xBB\xBF"))
        {
            std::abort();
        }
    }
    else if (first.error() != second.error())
    {
        std::abort();
    }

    const auto request = ue::host::ParseRequest(input);
    const auto repeated = ue::host::ParseRequest(input);
    if (request.has_value() != repeated.has_value() ||
        (!request && request.error() != repeated.error()))
        std::abort();
    if (request &&
        (first || request->TimeoutMs < 1 || request->TimeoutMs > 60000 ||
         request->Input != repeated->Input || request->TimeoutMs != repeated->TimeoutMs ||
         request->Contribution != repeated->Contribution ||
         request->Contract != repeated->Contract || !request->Contribution.HasValue() ||
         !request->Contract.HasValue() || request->Contribution.Text().size() > 127 ||
         request->Contract.Text().size() > 127 || size > ue::host::MaximumDocumentBytes))
        std::abort();
    const auto composition = ue::host::ParseCompositionRequest(input);
    const auto compositionRepeated = ue::host::ParseCompositionRequest(input);
    if (composition.has_value() != compositionRepeated.has_value() ||
        (!composition && composition.error() != compositionRepeated.error()))
        std::abort();
    if (composition &&
        (first || request || !composition->Plan.HasValue() ||
         composition->Plan.Text().size() > 127 || composition->Plan != compositionRepeated->Plan ||
         composition->PlanVersion.Major != compositionRepeated->PlanVersion.Major ||
         composition->PlanVersion.Minor != compositionRepeated->PlanVersion.Minor ||
         composition->PlanVersion.Patch != compositionRepeated->PlanVersion.Patch ||
         composition->Input != compositionRepeated->Input ||
         composition->TimeoutMs != compositionRepeated->TimeoutMs || composition->TimeoutMs < 1 ||
         composition->TimeoutMs > 60000 || size > ue::host::MaximumDocumentBytes ||
         input.find('\0') != std::string_view::npos || input.starts_with("\xEF\xBB\xBF")))
        std::abort();
    const auto plan = ue::host::ParseCompositionPlan(input);
    const auto planRepeated = ue::host::ParseCompositionPlan(input);
    if (plan.has_value() != planRepeated.has_value() ||
        (!plan && plan.error() != planRepeated.error()))
        std::abort();
    if (plan &&
        (first || request || composition || !plan->Id.HasValue() ||
         plan->Id != planRepeated->Id || plan->Entry != planRepeated->Entry ||
         plan->Definitions.size() != planRepeated->Definitions.size() ||
         plan->Definitions.empty() || plan->Definitions.size() > ue::host::MaximumDefinitions ||
         size > ue::host::MaximumPlanBytes))
        std::abort();
    return 0;
}
