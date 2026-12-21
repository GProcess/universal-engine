#include <ue/extension/Dependencies.hpp>

namespace ue::benchmarks
{
    // Independent manual resolver for the ordered chain workload only.
    // Equivalent owned metadata, edge, omission and order storage, then validation.
    bool ReferenceDependencyChain(std::span<const extension::TrustAssessment> nodes) noexcept
    {
        using namespace extension;
        try
        {
            std::vector<ExtensionMetadata> copies;
            std::vector<SResolvedDependency> edges;
            std::vector<SOmittedDependency> omitted;
            std::vector<std::size_t> order;
            copies.reserve(nodes.size());
            edges.reserve(nodes.size() - 1);
            omitted.reserve(nodes.size() - 1);
            order.reserve(nodes.size());
            for (std::size_t i = 0; i < nodes.size(); ++i)
            {
                if (!nodes[i].IsApproved())
                    return false;
                const auto& candidate = nodes[i].Candidate();
                auto copy = candidate.Clone();
                if (!copy)
                    return false;
                copies.push_back(std::move(*copy));
                const auto deps = candidate.Dependencies();
                if (i + 1 == nodes.size())
                {
                    if (!deps.empty())
                        return false;
                }
                else
                {
                    const auto& target = nodes[i + 1].Candidate();
                    if (deps.size() != 1 || deps[0].Kind != EDependencyKind::Required ||
                        deps[0].Id != target.Id() || !deps[0].Constraint.Accepts(target.Version()))
                        return false;
                    edges.push_back({i, i + 1, EDependencyKind::Required});
                }
            }
            for (std::size_t i = nodes.size(); i > 0; --i)
                order.push_back(i - 1);
            for (std::size_t i = 0; i < nodes.size(); ++i)
            {
                if (!copies[i].Matches(nodes[i].Candidate()) || order[i] != nodes.size() - i - 1)
                    return false;
                if (i + 1 < nodes.size() &&
                    edges[i] != SResolvedDependency{i, i + 1, EDependencyKind::Required})
                    return false;
            }
            return omitted.empty();
        }
        catch (const std::bad_alloc&)
        {
            return false;
        }
    }
} // namespace ue::benchmarks
