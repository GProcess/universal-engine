#include "CompositionSelection.hpp"

#include <algorithm>
#include <new>

namespace ue::host
{
    std::expected<SSelectedOffer, ECode>
    SelectOffer(const SProfile& profile, const information::ContributionId& contribution,
                SVersion contributionVersion, const information::ContractId& contractId,
                SVersion contractVersion) noexcept
    {
        const SModule* moduleFound = nullptr;
        const SExternalSource* externalFound = nullptr;
        const SOffer* offerFound = nullptr;
        const auto select = [&](std::span<const SOffer> offers, const SModule* module,
                                const SExternalSource* external)
        {
            for (const auto& offer : offers)
            {
                if (offer.Id != contribution ||
                    !information::VersionsEqual(offer.Version, contributionVersion))
                    continue;
                if (offerFound)
                    return false;
                moduleFound = module;
                externalFound = external;
                offerFound = &offer;
            }
            return true;
        };
        for (const auto& module : profile.Modules)
            if (!select(module.Offers, &module, nullptr))
                return std::unexpected(ECode::Ambiguous);
        for (const auto& source : profile.External)
            if (!select(source.Offers, nullptr, &source))
                return std::unexpected(ECode::Ambiguous);
        if (!offerFound)
            return std::unexpected(ECode::NotFound);
        const auto view = offerFound->Contract;
        if (!view.CheckAssociations())
            return std::unexpected(ECode::Incompatible);
        const auto& descriptor = view.Signature().Descriptor();
        if (descriptor.Id() != contractId ||
            !information::VersionsEqual(descriptor.Version(), contractVersion) ||
            contract::detail::ClassifyScalarProfile(view) ==
                contract::detail::EScalarProfile::Unsupported)
            return std::unexpected(ECode::Incompatible);
        const contract::ContractView* canonical = nullptr;
        for (const auto& candidate : profile.Contracts)
        {
            if (!candidate.CheckAssociations())
                continue;
            const auto& id = candidate.Signature().Descriptor();
            if (id.Id() != contractId || !information::VersionsEqual(id.Version(), contractVersion))
                continue;
            if (canonical)
                return std::unexpected(ECode::Ambiguous);
            canonical = &candidate;
        }
        if (!canonical || &canonical->Signature() != &view.Signature() ||
            canonical->Conditions() != view.Conditions() ||
            canonical->Declarations() != view.Declarations())
            return std::unexpected(ECode::Incompatible);
        return SSelectedOffer{moduleFound, offerFound, externalFound};
    }

    TResult<void> CheckSelectedBinding(const SSelectedOffer& selected,
                                       const contributions::ContributionBinding& binding) noexcept
    {
        if (!selected.Offer || bool(selected.Module) == bool(selected.External))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        if (const auto checked = binding.CheckAssociations(); !checked)
            return checked;
        const auto contribution = binding.Contribution();
        const auto& descriptor = contribution.Descriptor();
        const auto& offer = *selected.Offer;
        const auto offered = contribution.Contract();
        const auto same = [](contract::ContractView a, contract::ContractView b)
        {
            return &a.Signature() == &b.Signature() && a.Conditions() == b.Conditions() &&
                   a.Declarations() == b.Declarations();
        };
        const auto& origin = selected.Module ? selected.Module->Declaration.Id()
                                             : selected.External->Origin;
        if (descriptor.Id() != offer.Id ||
            !information::VersionsEqual(descriptor.Version(), offer.Version) ||
            descriptor.Kind() != offer.Kind ||
            descriptor.Origin() != origin || !offered ||
            !same(*offered, offer.Contract) || !same(binding.RequestedContract(), offer.Contract))
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        return {};
    }

    std::expected<SPlanSelection, ECode> SelectCompositionPlan(const SProfile& profile,
                                                               const SCompositionPlan& plan,
                                                               std::size_t maxContributions,
                                                               const SDeadline* deadline) noexcept
    {
        try
        {
            if (deadline && deadline->Expired())
                return std::unexpected(ECode::DeadlineExceeded);
            if (!FitsInventory({&profile, 1}, maxContributions))
                return std::unexpected(ECode::LimitExceeded);

            SPlanSelection selection;
            std::size_t properties = MaximumPlanProperties;
            std::size_t identifierBytes = MaximumPlanIdentifierBytes;
            for (std::size_t definition = 0; definition < plan.Definitions.size(); ++definition)
            {
                const auto& nodes = plan.Definitions[definition].Nodes;
                for (std::size_t node = 0; node < nodes.size(); ++node)
                {
                    if (deadline && deadline->Expired())
                        return std::unexpected(ECode::DeadlineExceeded);
                    if (!nodes[node].Offer)
                        continue;
                    const auto& request = *nodes[node].Offer;
                    auto selected =
                        SelectOffer(profile, request.Contribution, request.ContributionVersion,
                                    request.Contract, request.ContractVersion);
                    if (!selected)
                        return std::unexpected(selected.error());

                    const auto view = selected->Offer->Contract;
                    const auto* input = view.Signature().Inputs().front().Representation();
                    const auto* output = view.Signature().Outputs().front().Representation();
                    if (input != output ||
                        (selection.Representation && selection.Representation != input))
                        return std::unexpected(ECode::Incompatible);
                    selection.Representation = input;
                    const auto declared = view.Declarations()->Properties();
                    if (declared.size() > properties)
                        return std::unexpected(ECode::LimitExceeded);
                    properties -= declared.size();
                    std::size_t effects = 0;
                    std::size_t requirements = 0;
                    for (const auto& property : declared)
                    {
                        const auto length = property.Id().Text().size();
                        if (length > identifierBytes)
                            return std::unexpected(ECode::LimitExceeded);
                        identifierBytes -= length;
                        effects += property.Kind() == contract::EContractPropertyKind::Effect;
                        requirements += property.Kind() ==
                                        contract::EContractPropertyKind::AuthorityRequirement;
                    }
                    // Match the exact single-operation host-owned effect profile.
                    // Existence or approval of the deployment's live policy is
                    // a separate execution-time question.
                    if ((effects != 0 || requirements != 0) && (effects != 1 || requirements != 1))
                        return std::unexpected(ECode::Incompatible);
                    selection.Leaves.push_back({definition, node, *selected});
                }
            }
            if (!selection.Representation)
                return std::unexpected(ECode::InvalidRequest);
            if (deadline && deadline->Expired())
                return std::unexpected(ECode::DeadlineExceeded);
            return selection;
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(ECode::LimitExceeded);
        }
        catch (...)
        {
            return std::unexpected(ECode::InternalError);
        }
    }
} // namespace ue::host
