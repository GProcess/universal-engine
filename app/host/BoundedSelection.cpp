#include "BoundedSelection.hpp"

#include "Configuration.hpp"

#include <algorithm>

namespace ue::host
{
    namespace
    {
        namespace io = interop;

        bool ValidMember(const SBoundedMember& member) noexcept
        {
            if (!boundary::detail::ValidIdentity(member.Origin) || member.Offers.empty() ||
                member.Offers.size() > process::interaction::MaxContributions)
                return false;
            switch (member.Route)
            {
            case EBoundedRoute::Native:
                if (!member.Native || member.External || member.Wasm)
                    return false;
                break;
            case EBoundedRoute::External:
                if (member.Native || !member.External || member.Wasm ||
                    !member.External->Specification ||
                    member.External->Origin.Text() != member.Origin)
                    return false;
                break;
            case EBoundedRoute::Wasm:
                if (member.Native || member.External || !member.Wasm || !member.Wasm->Deployment ||
                    member.Offers.size() != 1 || member.Origin != "ue.wasm")
                    return false;
                break;
            default:
                return false;
            }
            for (const auto& offer : member.Offers)
                if (!process::interaction::detail::ValidIdentity(offer.Identity.Id) ||
                    !process::interaction::detail::ValidIdentity(offer.Identity.Kind) ||
                    !process::interaction::detail::ValidIdentity(offer.Identity.Contract) ||
                    !io::detail::ValidateAssociation(offer.Input) ||
                    !io::detail::ValidateAssociation(offer.Output))
                    return false;
            return true;
        }

        std::expected<SBoundedLeaf, ECode>
        SelectOffer(const SBoundedProfile& profile, EBoundedRoute route,
                    std::string_view contribution, SVersion contributionVersion,
                    std::string_view contract, SVersion contractVersion) noexcept
        {
            SBoundedLeaf selected;
            bool versionMismatch = false;
            for (const auto& member : profile.Members)
            {
                if (member.Route != route)
                    continue;
                for (const auto& offer : member.Offers)
                {
                    const auto& id = offer.Identity;
                    if (id.Id != contribution)
                        continue;
                    if (!io::detail::EqualVersion(id.Version, contributionVersion))
                    {
                        versionMismatch = true;
                        continue;
                    }
                    if (selected.Offer)
                        return std::unexpected(ECode::Ambiguous);
                    selected = {&member, &offer, nullptr};
                }
            }
            if (!selected.Offer)
                return std::unexpected(versionMismatch ? ECode::Incompatible : ECode::NotFound);
            const auto& id = selected.Offer->Identity;
            if (id.Contract != contract ||
                !io::detail::EqualVersion(id.ContractVersion, contractVersion))
                return std::unexpected(ECode::Incompatible);
            return selected;
        }

        std::expected<SBoundedLeaf, ECode>
        SelectAdapter(const SBoundedProfile& profile,
                      const SBoundedAdapterSelection& request) noexcept
        {
            const auto selected = io::detail::SelectAdapter(profile.Adapters, request.View());
            if (!selected)
                return std::unexpected(ECode::Incompatible);
            constexpr information::SConversionPolicy policy{false, true, true, true};
            if (!io::detail::CheckAdapter(**selected, policy))
                return std::unexpected(ECode::Incompatible);
            return SBoundedLeaf{nullptr, nullptr, *selected};
        }

        std::size_t MaximumSize(interop::SExpectedValue association) noexcept
        {
            const auto payload = association.Representation == io::ERepresentation::KeyedUInt64
                                     ? io::MaximumBatchSize
                                     : io::MaximumValueSize;
            return boundary::FrameHeaderSize + boundary::FrameMetadataSize +
                   association.SemanticId.size() +
                   io::detail::RepresentationId(association.Representation).size() + payload;
        }

        std::expected<void, ECode> Append(SBoundedSelection& selection, SBoundedLeaf leaf) noexcept
        {
            if (selection.Count &&
                !io::detail::SameAssociation(selection.Leaves[selection.Count - 1].Output(),
                                             leaf.Input()))
                return std::unexpected(ECode::Incompatible);
            if (!selection.Budget.Charge(MaximumSize(leaf.Input()), MaximumSize(leaf.Output())))
                return std::unexpected(ECode::LimitExceeded);
            if (leaf.Member &&
                std::ranges::find(selection.Required(), leaf.Member) == selection.Required().end())
                selection.Members[selection.MemberCount++] = leaf.Member;
            selection.Leaves[selection.Count++] = leaf;
            return {};
        }
    } // namespace

    std::string_view RouteName(EBoundedRoute route) noexcept
    {
        switch (route)
        {
        case EBoundedRoute::Native:
            return "native";
        case EBoundedRoute::External:
            return "external";
        case EBoundedRoute::Wasm:
            return "wasm";
        }
        return {};
    }

    bool FitsBoundedInventory(std::span<const SBoundedProfile> profiles, std::size_t limit) noexcept
    {
        if (limit > MaximumContributions || profiles.size() > MaximumContributions)
            return false;
        for (const auto& profile : profiles)
        {
            if (!boundary::detail::ValidIdentity(profile.Id) || profile.Members.empty() ||
                profile.Members.size() > MaximumContributions ||
                profile.Adapters.size() > MaximumContributions)
                return false;
            for (const auto& member : profile.Members)
            {
                if (!ValidMember(member) || member.Offers.size() > limit)
                    return false;
                limit -= member.Offers.size();
            }
        }
        return true;
    }

    std::expected<SBoundedSelection, ECode>
    SelectBoundedInvocation(const SBoundedProfile& profile, const SBoundedRequest& request,
                            std::size_t limit, const SDeadline* deadline) noexcept
    {
        if (deadline && deadline->Expired())
            return std::unexpected(ECode::DeadlineExceeded);
        if (!FitsBoundedInventory({&profile, 1}, limit))
            return std::unexpected(ECode::LimitExceeded);
        const auto leaf = SelectOffer(profile, request.Route, request.Contribution.Text(),
                                      request.ContributionVersion, request.Contract.Text(),
                                      request.ContractVersion);
        if (!leaf)
            return std::unexpected(leaf.error());
        SBoundedSelection selection;
        if (const auto added = Append(selection, *leaf); !added)
            return std::unexpected(added.error());
        if (deadline && deadline->Expired())
            return std::unexpected(ECode::DeadlineExceeded);
        return selection;
    }

    std::expected<SBoundedSelection, ECode> SelectBoundedPlan(const SBoundedProfile& profile,
                                                              const SBoundedPlan& plan,
                                                              std::size_t limit,
                                                              const SDeadline* deadline) noexcept
    {
        if (deadline && deadline->Expired())
            return std::unexpected(ECode::DeadlineExceeded);
        if (!FitsBoundedInventory({&profile, 1}, limit) || plan.Sites.empty() ||
            plan.Sites.size() > MaximumBoundedOperations)
            return std::unexpected(ECode::LimitExceeded);
        SBoundedSelection selection;
        for (const auto& site : plan.Sites)
        {
            if (deadline && deadline->Expired())
                return std::unexpected(ECode::DeadlineExceeded);
            if (site.Definition >= plan.Definitions.size() ||
                site.Node >= plan.Definitions[site.Definition].Nodes.size())
                return std::unexpected(ECode::InvalidRequest);
            const auto& node = plan.Definitions[site.Definition].Nodes[site.Node];
            if (bool(node.Offer) == bool(node.Adapter) || !node.Definition.empty())
                return std::unexpected(ECode::InvalidRequest);
            const auto leaf = node.Offer ? SelectOffer(profile, node.Offer->Route,
                                                       node.Offer->Offer.Contribution.Text(),
                                                       node.Offer->Offer.ContributionVersion,
                                                       node.Offer->Offer.Contract.Text(),
                                                       node.Offer->Offer.ContractVersion)
                                         : SelectAdapter(profile, *node.Adapter);
            if (!leaf)
                return std::unexpected(leaf.error());
            if (const auto added = Append(selection, *leaf); !added)
                return std::unexpected(added.error());
        }
        if (deadline && deadline->Expired())
            return std::unexpected(ECode::DeadlineExceeded);
        return selection;
    }
} // namespace ue::host
