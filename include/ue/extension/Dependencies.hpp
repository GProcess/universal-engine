#pragma once

#include <ue/extension/Trust.hpp>

#include <array>
#include <bitset>
#include <vector>

namespace ue::extension
{
    inline constexpr std::size_t MaxDependencyCandidates = 128;

    enum class EDependencyError
    {
        Limit,
        InvalidCandidate,
        AmbiguousIdentity,
        Missing,
        Unapproved,
        IncompatibleVersion,
        Cycle,
        ResourceExhausted
    };

    struct SDependencyFailure
    {
        EDependencyError Reason;
        // NUL-terminated canonical IDs. Empty when no specific ID applies.
        std::array<char, MaxExtensionIdBytes + 1> Source{};
        std::array<char, MaxExtensionIdBytes + 1> Target{};
    };

    struct SResolvedDependency
    {
        std::size_t Source;
        std::size_t Target;
        EDependencyKind Kind;

        [[nodiscard]] bool operator==(const SResolvedDependency&) const noexcept = default;
    };

    struct SOmittedDependency
    {
        std::size_t Source;
        std::size_t Declaration;
        EDependencyError Reason;

        [[nodiscard]] bool operator==(const SOmittedDependency&) const noexcept = default;
    };

    // An owned plan of the approved selected set, not a permit to load or activate.
    // Indices refer to Candidates(), ordered by canonical identity.
    class DependencyPlan final
    {
    public:
        DependencyPlan(const DependencyPlan&) = delete;
        DependencyPlan& operator=(const DependencyPlan&) = delete;
        DependencyPlan(DependencyPlan&&) noexcept = default;
        DependencyPlan& operator=(DependencyPlan&&) noexcept = default;

        [[nodiscard]] std::span<const ExtensionMetadata> Candidates() const& noexcept
        {
            return Candidates_;
        }
        std::span<const ExtensionMetadata> Candidates() const&& = delete;

        [[nodiscard]] std::span<const SResolvedDependency> Relations() const& noexcept
        {
            return Relations_;
        }
        std::span<const SResolvedDependency> Relations() const&& = delete;

        [[nodiscard]] std::span<const SOmittedDependency> Omitted() const& noexcept
        {
            return Omitted_;
        }
        std::span<const SOmittedDependency> Omitted() const&& = delete;

        [[nodiscard]] std::span<const std::size_t> Order() const& noexcept
        {
            return Order_;
        }
        std::span<const std::size_t> Order() const&& = delete;

        // Borrow immutable, live host assessments during the call only.
        // Every approved supplied assessment is an explicitly selected root.
        // Unapproved assessments are never included; they can explain a refusal.
        [[nodiscard]] static std::expected<DependencyPlan, SDependencyFailure>
        Resolve(std::span<const TrustAssessment> assessments) noexcept
        {
            using enum EDependencyError;
            if (assessments.size() > MaxDependencyCandidates)
                return std::unexpected(Failure(Limit));

            std::array<const TrustAssessment*, MaxDependencyCandidates> inventory{};
            std::size_t count = 0;
            for (const auto& assessment : assessments)
            {
                if (!assessment.Candidate().HasValue())
                    return std::unexpected(Failure(InvalidCandidate));
                inventory[count++] = &assessment;
            }
            auto sorted = std::span{inventory}.first(count);
            std::ranges::sort(sorted, [](const auto* a, const auto* b)
                              { return a->Candidate().Id() < b->Candidate().Id(); });
            for (std::size_t i = 1; i < count; ++i)
            {
                if (sorted[i - 1]->Candidate().Id() == sorted[i]->Candidate().Id())
                    return std::unexpected(
                        Failure(AmbiguousIdentity, sorted[i]->Candidate().Id().Text()));
            }

            try
            {
                DependencyPlan plan;
                std::size_t approved = 0;
                std::size_t declarations = 0;
                for (const auto* candidate : sorted)
                {
                    if (candidate->IsApproved())
                    {
                        ++approved;
                        declarations += candidate->Candidate().Dependencies().size();
                    }
                }
                plan.Candidates_.reserve(approved);
                plan.Relations_.reserve(declarations);
                plan.Omitted_.reserve(declarations);
                plan.Order_.reserve(approved);
                for (const auto* candidate : sorted)
                {
                    if (!candidate->IsApproved())
                        continue;
                    auto copy = candidate->Candidate().Clone();
                    if (!copy)
                        return std::unexpected(
                            Failure(ResourceExhausted, candidate->Candidate().Id().Text()));
                    plan.Candidates_.push_back(std::move(*copy));
                }

                const auto n = plan.Candidates_.size();
                using Row = std::bitset<MaxDependencyCandidates>;
                std::array<Row, MaxDependencyCandidates> graph{};
                std::array<Row, MaxDependencyCandidates> reach{};

                // Required edges first. Optional edges never override required edges.
                for (const auto kind : {EDependencyKind::Required, EDependencyKind::Optional})
                {
                    if (kind == EDependencyKind::Optional)
                    {
                        // Transitive closure of required edges; any diagonal is a cycle.
                        reach = graph;
                        for (std::size_t k = 0; k < n; ++k)
                            for (std::size_t i = 0; i < n; ++i)
                                if (reach[i].test(k))
                                    reach[i] |= reach[k];
                        for (std::size_t i = 0; i < n; ++i)
                            if (reach[i].test(i))
                                return std::unexpected(
                                    Failure(Cycle, plan.Candidates_[i].Id().Text()));
                    }
                    for (std::size_t i = 0; i < n; ++i)
                    {
                        const auto& source = plan.Candidates_[i];
                        const auto deps = source.Dependencies();
                        for (std::size_t d = 0; d < deps.size(); ++d)
                        {
                            const auto& dep = deps[d];
                            if (dep.Kind != kind)
                                continue;
                            const auto target = std::ranges::lower_bound(
                                plan.Candidates_, dep.Id, {},
                                [](const ExtensionMetadata& metadata)
                                    -> const information::ExtensionId& { return metadata.Id(); });
                            std::optional<EDependencyError> failure;
                            std::size_t j = 0;
                            if (target == plan.Candidates_.end() || target->Id() != dep.Id)
                            {
                                const auto observed =
                                    std::ranges::find_if(sorted, [&](const auto* a)
                                                         { return a->Candidate().Id() == dep.Id; });
                                failure = observed == sorted.end() ? Missing : Unapproved;
                            }
                            else
                            {
                                j = static_cast<std::size_t>(target - plan.Candidates_.begin());
                                if (!dep.Constraint.Accepts(target->Version()))
                                    failure = IncompatibleVersion;
                                else if (kind == EDependencyKind::Optional && reach[j].test(i))
                                    failure = Cycle;
                            }
                            if (failure)
                            {
                                if (kind == EDependencyKind::Required)
                                    return std::unexpected(
                                        Failure(*failure, source.Id().Text(), dep.Id.Text()));
                                plan.Omitted_.push_back({i, d, *failure});
                                continue;
                            }
                            graph[i].set(j);
                            plan.Relations_.push_back({i, j, kind});
                            if (kind == EDependencyKind::Optional)
                            {
                                auto descendants = reach[j];
                                descendants.set(j);
                                for (std::size_t k = 0; k < n; ++k)
                                    if (k == i || reach[k].test(i))
                                        reach[k] |= descendants;
                            }
                        }
                    }
                }

                Row done;
                for (std::size_t step = 0; step < n; ++step)
                {
                    bool found = false;
                    for (std::size_t i = 0; i < n; ++i)
                    {
                        if (!done.test(i) && (graph[i] & ~done).none())
                        {
                            plan.Order_.push_back(i);
                            done.set(i);
                            found = true;
                            break;
                        }
                    }
                    if (!found)
                        return std::unexpected(Failure(Cycle));
                }
                return plan;
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(Failure(ResourceExhausted));
            }
        }

    private:
        DependencyPlan() = default;

        [[nodiscard]] static SDependencyFailure Failure(EDependencyError reason,
                                                        std::string_view source = {},
                                                        std::string_view target = {}) noexcept
        {
            SDependencyFailure failure{reason};
            std::ranges::copy(source, failure.Source.begin());
            std::ranges::copy(target, failure.Target.begin());
            return failure;
        }

        std::vector<ExtensionMetadata> Candidates_;
        std::vector<SResolvedDependency> Relations_;
        std::vector<SOmittedDependency> Omitted_;
        std::vector<std::size_t> Order_;
    };
} // namespace ue::extension
