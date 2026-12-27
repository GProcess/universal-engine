#include "CompositionSession.hpp"

#include <algorithm>
#include <new>
#include <utility>

namespace ue::host
{
    namespace
    {
        const auto Invalid = std::make_error_code(std::errc::invalid_argument);
        const auto Denied = std::make_error_code(std::errc::permission_denied);
        const auto TimedOut = std::make_error_code(std::errc::timed_out);
        const auto TooLarge = std::make_error_code(std::errc::value_too_large);
    } // namespace

    TResult<CompositionLeases> AcquireCompositionLeases(Discovery& session,
                                                        const SPlanSelection& selection,
                                                        const SDeadline* deadline) noexcept
    {
        try
        {
            if (selection.Leaves.size() > MaximumPlanNodes)
                return std::unexpected(TooLarge);
            CompositionLeases owners;
            owners.reserve(selection.Leaves.size());
            for (const auto& leaf : selection.Leaves)
            {
                if (deadline && deadline->Expired())
                    return std::unexpected(TimedOut);
                if (!leaf.Selected.Offer ||
                    bool(leaf.Selected.Module) == bool(leaf.Selected.External))
                    return std::unexpected(Invalid);
                const auto& offer = *leaf.Selected.Offer;
                if (leaf.Selected.External)
                {
                    const auto acquired = session.AcquireExternal(*leaf.Selected.External, offer);
                    if (!acquired)
                        return std::unexpected(acquired.error());
                    const auto binding =
                        contributions::ContributionBinding::Create(offer.Contract, acquired->View);
                    if (!binding)
                        return std::unexpected(binding.error());
                    if (const auto checked = CheckSelectedBinding(leaf.Selected, *binding);
                        !checked)
                        return std::unexpected(checked.error());
                    owners.push_back(std::make_unique<SLeasedCompositionLeaf>(
                        leaf, acquired->Session, *binding));
                    continue;
                }
                auto lease = session.Acquire(offer.Id, offer.Version);
                if (!lease)
                    return std::unexpected(lease.error());
                const auto view = lease->View();
                if (!view)
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                auto binding = contributions::ContributionBinding::Create(offer.Contract, *view);
                if (!binding)
                    return std::unexpected(binding.error());
                if (const auto checked = CheckSelectedBinding(leaf.Selected, *binding); !checked)
                    return std::unexpected(checked.error());
                owners.push_back(
                    std::make_unique<SLeasedCompositionLeaf>(leaf, std::move(*lease), *binding));
            }
            if (deadline && deadline->Expired())
                return std::unexpected(TimedOut);
            return owners;
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (...)
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }
    }

    void CompositionScopes::Revoke() noexcept
    {
        for (auto site = Sites_.rbegin(); site != Sites_.rend(); ++site)
            for (auto grant = (*site)->Grants.rbegin(); grant != (*site)->Grants.rend(); ++grant)
                if (*grant)
                    static_cast<void>((*grant)->Revoker.Revoke());
    }

    class ScopeCompiler final
    {
        using Scopes = CompositionScopes;
        using SequenceScopes = composition::SequenceAuthorityScopes;

        struct SRequest
        {
            Scopes::SSite* Site;
            std::size_t Node;
            const SOffer* Offer;
            const authority::ProtectedOperation* Operation;
            const contract::ContractProperty* Requirement;
        };

    public:
        ScopeCompiler(const SCompositionPlan& plan, const SPlanSelection& selection,
                      std::span<const SExecutionLeaf> leaves,
                      const ExecutableComposition& executable, const SInvocationPolicy& policy,
                      SDeadline deadline)
            : Plan_(plan), Selection_(selection), Leaves_(leaves), Executable_(executable),
              Policy_(policy), Deadline_(deadline)
        {
        }

        TResult<std::unique_ptr<CompositionScopes>> Run()
        {
            if (Deadline_.Expired())
                return std::unexpected(TimedOut);
            if (Plan_.Definitions.empty() || Plan_.Definitions.size() > MaximumDefinitions ||
                Leaves_.size() != Selection_.Leaves.size() || Leaves_.size() > MaximumPlanNodes)
                return std::unexpected(Invalid);
            for (const auto& selected : Selection_.Leaves)
            {
                const auto match = [&](const SExecutionLeaf& leaf)
                {
                    return selected.Definition == leaf.Definition &&
                           selected.Node == leaf.Step.Node;
                };
                if (std::ranges::count_if(Leaves_, match) != 1)
                    return std::unexpected(Invalid);
                if (const auto checked =
                        CheckExecutionLeaf(*std::ranges::find_if(Leaves_, match), selected);
                    !checked)
                    return std::unexpected(checked.error());
            }

            const auto entry = Find(Plan_.Entry);
            if (!entry)
                return std::unexpected(Invalid);
            Result_ = std::make_unique<Scopes>();
            if (const auto built = Build(*entry, 1); !built)
                return std::unexpected(built.error());
            if (const auto validated = Executable_.Validate(Result_->Views()); !validated)
                return std::unexpected(validated.error().Error);

            // Validate all associations and scope shapes before issuing authority.
            for (const auto& request : Requests_)
                if (const auto issued = Issue(request); !issued)
                    return std::unexpected(issued.error());
            if (Deadline_.Expired())
                return std::unexpected(TimedOut);
            return std::move(Result_);
        }

    private:
        std::optional<std::size_t> Find(std::string_view name) const noexcept
        {
            for (std::size_t index = 0; index < Plan_.Definitions.size(); ++index)
                if (Plan_.Definitions[index].Name == name)
                    return index;
            return {};
        }

        TResult<SequenceScopes> Sequence(std::size_t index, bool enabled)
        {
            const auto& definition = Plan_.Definitions[index];
            if (definition.Kind != EPlanKind::Sequence ||
                definition.Nodes.size() > MaximumPlanNodes)
                return std::unexpected(Invalid);
            const auto count = definition.Nodes.size();
            if (!enabled)
                return SequenceScopes{Result_->Empty_.data(), count};
            if (count > RemainingNodes_)
                return std::unexpected(TooLarge);
            RemainingNodes_ -= count;
            auto site = std::make_unique<Scopes::SSite>(count);
            for (std::size_t node = 0; node < count; ++node)
            {
                const auto selected =
                    std::ranges::find_if(Selection_.Leaves, [&](const SSelectedLeaf& leaf)
                                         { return leaf.Definition == index && leaf.Node == node; });
                const auto leaf = std::ranges::find_if(
                    Leaves_, [&](const SExecutionLeaf& candidate)
                    { return candidate.Definition == index && candidate.Step.Node == node; });
                if (selected == Selection_.Leaves.end() || leaf == Leaves_.end())
                    return std::unexpected(Invalid);
                const auto* endpoint =
                    std::get_if<composition::SProtectedSequenceEndpoint>(&leaf->Step.Endpoint);
                if (!endpoint)
                    continue;
                const auto mappings = endpoint->Endpoint.get().Effects().Bindings();
                if (mappings.size() != 1 || mappings.front().Requirements.size() != 1)
                    return std::unexpected(Invalid);
                const auto& mapping = mappings.front();
                Requests_.push_back({site.get(), node, selected->Selected.Offer,
                                     &mapping.Operation.get(),
                                     &mapping.Requirements.front().get()});
            }
            const SequenceScopes view{site->Views};
            Result_->Sites_.push_back(std::move(site));
            return view;
        }

        TResult<void> Build(std::size_t index, std::size_t depth)
        {
            if (Deadline_.Expired())
                return std::unexpected(TimedOut);
            if (depth > MaximumExpansionDepth || RemainingOccurrences_ == 0)
                return std::unexpected(TooLarge);
            --RemainingOccurrences_;
            const auto& definition = Plan_.Definitions[index];
            if (Active_[index])
                return std::unexpected(Invalid);
            Active_[index] = true;
            switch (definition.Kind)
            {
            case EPlanKind::Sequence:
            {
                auto scope = Sequence(index, true);
                if (!scope)
                    return std::unexpected(scope.error());
                Result_->Views_.emplace_back(*scope);
                break;
            }
            case EPlanKind::Graph:
                for (const auto& node : definition.Nodes)
                {
                    const auto child = Find(node.Definition);
                    if (!child)
                        return std::unexpected(Invalid);
                    if (const auto built = Build(*child, depth + 1); !built)
                        return built;
                }
                break;
            case EPlanKind::Conditional:
            case EPlanKind::Repetition:
            {
                const auto first = Find(definition.First);
                const auto second = Find(definition.Second);
                if (!first || !second)
                    return std::unexpected(Invalid);
                const bool enabled =
                    definition.Kind != EPlanKind::Repetition || definition.MaxIterations != 0;
                auto a = Sequence(*first, enabled);
                if (!a)
                    return std::unexpected(a.error());
                auto b = Sequence(*second, true);
                if (!b)
                    return std::unexpected(b.error());
                Result_->Views_.emplace_back(
                    composition::SControlScopes{SequenceScopes{Result_->Empty_.data(), 1}, *a, *b});
                break;
            }
            default:
                return std::unexpected(Invalid);
            }
            Active_[index] = false;
            return {};
        }

        TResult<void> Issue(const SRequest& request)
        {
            if (Deadline_.Expired())
                return std::unexpected(TimedOut);
            if (!Policy_.Approve)
                return std::unexpected(Denied);
            const auto approved = Policy_.Approve(*request.Offer, *request.Operation,
                                                  *request.Requirement, Policy_.Context);
            if (Deadline_.Expired())
                return std::unexpected(TimedOut);
            if (!approved || &approved->Operation.get() != request.Operation ||
                &approved->Requirement.get() != request.Requirement)
                return std::unexpected(Denied);
            const auto expires = std::min(approved->ExpiresAt, Deadline_.End);
            if (Clock::now() >= expires)
                return std::unexpected(Denied);
            auto grant = authority::SControlledAuthority::Issue(
                std::cref(*request.Operation), std::cref(*request.Requirement),
                {.DelegationDepth = 0, .ExpiresAt = expires});
            if (!grant)
                return std::unexpected(grant.error());
            auto& site = *request.Site;
            auto& owner = site.Grants[request.Node];
            owner.emplace(std::move(*grant));
            site.References.push_back(std::cref(owner->Grant));
            site.Views[request.Node] = authority::AuthorityScopeView{&site.References.back(), 1};
            return {};
        }

        const SCompositionPlan& Plan_;
        const SPlanSelection& Selection_;
        std::span<const SExecutionLeaf> Leaves_;
        const ExecutableComposition& Executable_;
        const SInvocationPolicy& Policy_;
        SDeadline Deadline_;
        std::unique_ptr<Scopes> Result_;
        std::vector<SRequest> Requests_;
        std::array<bool, MaximumDefinitions> Active_{};
        std::size_t RemainingOccurrences_ = MaximumActivations;
        std::size_t RemainingNodes_ = MaximumLeafInvocations;
    };

    TResult<std::unique_ptr<CompositionScopes>>
    IssueCompositionScopes(const SCompositionPlan& plan, const SPlanSelection& selection,
                           std::span<const SExecutionLeaf> leaves,
                           const ExecutableComposition& executable, const SInvocationPolicy& policy,
                           SDeadline deadline) noexcept
    {
        try
        {
            return ScopeCompiler{plan, selection, leaves, executable, policy, deadline}.Run();
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (...)
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }
    }
} // namespace ue::host
