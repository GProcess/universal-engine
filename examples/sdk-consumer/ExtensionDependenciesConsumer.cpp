#include <ue/extension/Dependencies.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

namespace
{
    using namespace ue;
    using namespace ue::extension;
    using enum EDependencyKind;
    using enum EDependencyError;

    constexpr std::string_view Digest =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    constexpr std::array Abi{abi::AbiV1};
    constexpr SVersionConstraint Exact{EVersionConstraint::Exact, {1, 0, 0}, {}};
    constexpr SVersionConstraint Range{EVersionConstraint::Range, {1, 0, 0}, {2, 0, 0}};
    constexpr std::string_view Declaration =
        "schema=2\nid=demo.a\nversion=1.0.0\nabi=1.0\n"
        "sha256=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\n"
        "dependencies=2\ndep=required,demo.b,range,1.0.0,2.0.0\n"
        "dep=optional,demo.c,exact,1.0.0\n";

    static_assert(Exact.Accepts({1, 0, 0}) && !Exact.Accepts({1, 0, 1}));
    static_assert(Range.Accepts({1, 9, 0}) && !Range.Accepts({2, 0, 0}));
    static_assert(!std::is_copy_constructible_v<DependencyPlan>);

    ETrustDecision Approve(const ExtensionMetadata&, const SHostEvidence&, void*) noexcept
    {
        return ETrustDecision::Approved;
    }

    TrustAssessment Make(std::string_view id, std::span<const SDependencyDeclaration> deps = {},
                         bool approved = true, SVersion version = {1, 0, 0})
    {
        auto candidate = ExtensionMetadata::Create(2, id, version, Abi, Digest, deps);
        if (!candidate)
            std::abort();
        auto observed = candidate->Clone();
        if (!observed)
            std::abort();
        return TrustAssessment::Evaluate(std::move(*candidate), {&*observed, Digest},
                                         approved ? STrustPolicy{&Approve, nullptr}
                                                  : STrustPolicy{});
    }

    bool TestMetadata()
    {
        auto value = DiscoverExtension(Declaration);
        if (!value || value->Schema() != 2 || value->Dependencies().size() != 2)
            return false;
        const std::array reversed{SDependencyDeclaration{"demo.c", Optional, Exact},
                                  SDependencyDeclaration{"demo.b", Required, Range}};
        auto same = ExtensionMetadata::Create(2, "demo.a", {1, 0, 0}, Abi, Digest, reversed);
        if (!same || !same->Matches(*value))
            return false;
        const std::array changed{SDependencyDeclaration{"demo.b", Optional, Range},
                                 SDependencyDeclaration{"demo.c", Optional, Exact}};
        auto different = ExtensionMetadata::Create(2, "demo.a", {1, 0, 0}, Abi, Digest, changed);
        if (!different || different->Matches(*value))
            return false;
        const auto refused = TrustAssessment::Evaluate(std::move(*value), {&*different, Digest},
                                                       {&Approve, nullptr});
        if (refused.IsApproved() || refused.Reason() != ETrustReason::MetadataMismatch)
            return false;

        for (const auto suffix :
             {"dependencies=0\nextra=x\n", "dependencies=1\ndep=required,demo.a,exact,1.0.0\n",
              "dependencies=1\ndep=required,demo.b,range,2.0.0,1.0.0\n",
              "dependencies=1\ndep=required,demo.b,range,1.0.0,1.0.0\n",
              "dependencies=1\ndep=maybe,demo.b,exact,1.0.0\n",
              "dependencies=1\ndep=required,demo.b,exact,01.0.0\n",
              "dependencies=1\ndep=required,demo.b,exact,4294967296.0.0\n",
              "dependencies=2\ndep=required,demo.b,exact,1.0.0\n"
              "dep=optional,demo.b,exact,1.0.0\n",
              "dependencies=1\n", "dependencies=17\n", "dependencies=00\n"})
        {
            const auto prefix = Declaration.substr(0, Declaration.find("dependencies="));
            if (DiscoverExtension(std::string(prefix) + suffix))
                return false;
        }
        if (DiscoverExtension(std::string(Declaration) +
                              std::string(MaxDependencyMetadataBytes, 'x')) ||
            ExtensionMetadata::Create(1, "demo.a", {1, 0, 0}, Abi, Digest, reversed))
            return false;
        const std::array invalid{
            SDependencyDeclaration{"demo.b", static_cast<EDependencyKind>(9), Exact}};
        return !ExtensionMetadata::Create(2, "demo.a", {1, 0, 0}, Abi, Digest, invalid);
    }

    bool ErrorIs(std::span<const TrustAssessment> assessments, EDependencyError reason)
    {
        const auto plan = DependencyPlan::Resolve(assessments);
        return !plan && plan.error().Reason == reason;
    }

    bool TestGraph()
    {
        const std::array a{SDependencyDeclaration{"demo.b", Required, Range},
                           SDependencyDeclaration{"demo.c", Optional, Exact}};
        const std::array b{SDependencyDeclaration{"demo.d", Required, Exact}};
        const std::array d{SDependencyDeclaration{"demo.a", Optional, Exact}};
        std::vector<TrustAssessment> inputs;
        inputs.push_back(Make("demo.d", d));
        inputs.push_back(Make("demo.a", a));
        inputs.push_back(Make("demo.b", b));
        inputs.push_back(Make("demo.c", {}, false));
        auto plan = DependencyPlan::Resolve(inputs);
        const std::array<std::size_t, 3> expected{2, 1, 0};
        const std::array edges{SResolvedDependency{0, 1, Required},
                               SResolvedDependency{1, 2, Required}};
        const std::array omitted{SOmittedDependency{0, 1, Unapproved},
                                 SOmittedDependency{2, 0, Cycle}};
        if (!plan || !std::ranges::equal(plan->Order(), expected) ||
            !std::ranges::equal(plan->Relations(), edges) ||
            !std::ranges::equal(plan->Omitted(), omitted))
            return false;
        std::ranges::reverse(inputs);
        const auto repeated = DependencyPlan::Resolve(inputs);
        if (!repeated || !std::ranges::equal(repeated->Order(), expected) ||
            !std::ranges::equal(repeated->Relations(), edges) ||
            !std::ranges::equal(repeated->Omitted(), omitted))
            return false;
        inputs.clear();
        if (plan->Candidates()[0].Id().Text() != "demo.a" ||
            plan->Candidates()[0].DeclaredSha256() != Digest ||
            plan->Candidates()[0].Dependencies().size() != 2)
            return false;

        inputs.push_back(Make("demo.a", a));
        if (!ErrorIs(inputs, Missing))
            return false;
        inputs.push_back(Make("demo.b", {}, false));
        if (!ErrorIs(inputs, Unapproved))
            return false;
        inputs[1] = Make("demo.b", {}, true, {2, 0, 0});
        if (!ErrorIs(inputs, IncompatibleVersion))
            return false;
        const std::array back{SDependencyDeclaration{"demo.a", Required, Exact}};
        inputs[1] = Make("demo.b", back);
        if (!ErrorIs(inputs, Cycle))
            return false;
        inputs[1] = Make("demo.a");
        if (!ErrorIs(inputs, AmbiguousIdentity))
            return false;
        inputs.clear();
        const std::array optA{SDependencyDeclaration{"demo.b", Optional, Exact}};
        const std::array optB{SDependencyDeclaration{"demo.a", Optional, Exact}};
        inputs.push_back(Make("demo.b", optB));
        inputs.push_back(Make("demo.a", optA));
        const auto optionalCycle = DependencyPlan::Resolve(inputs);
        if (!optionalCycle || optionalCycle->Relations().size() != 1 ||
            optionalCycle->Relations()[0] != SResolvedDependency{0, 1, Optional} ||
            optionalCycle->Omitted().size() != 1 || optionalCycle->Omitted()[0].Reason != Cycle)
            return false;
        inputs.clear();
        inputs.push_back(Make("demo.a", optA));
        const auto absent = DependencyPlan::Resolve(inputs);
        if (!absent || absent->Omitted().size() != 1 || absent->Omitted()[0].Reason != Missing)
            return false;
        inputs.push_back(Make("demo.b", {}, true, {1, 0, 1}));
        const auto mismatch = DependencyPlan::Resolve(inputs);
        if (!mismatch || mismatch->Omitted().size() != 1 ||
            mismatch->Omitted()[0].Reason != IncompatibleVersion)
            return false;
        inputs.clear();
        for (std::size_t i = 0; i < MaxDependencyCandidates; ++i)
            inputs.push_back(Make("demo.node_" + std::to_string(i)));
        const auto maximum = DependencyPlan::Resolve(inputs);
        if (!maximum || maximum->Order().size() != MaxDependencyCandidates)
            return false;
        for (std::size_t i = 0; i < maximum->Order().size(); ++i)
            if (maximum->Order()[i] != i)
                return false;
        inputs.push_back(Make("demo.extra"));
        if (!ErrorIs(inputs, Limit))
            return false;
        inputs.clear();
        inputs.push_back(Make("demo.a"));
        auto moved = std::move(inputs.front());
        if (!moved.IsApproved() || !ErrorIs(inputs, InvalidCandidate))
            return false;
        const auto empty = DependencyPlan::Resolve({});
        return empty && empty->Order().empty();
    }
} // namespace

int main()
{
    if (!TestMetadata() || !TestGraph())
    {
        std::cerr << "Extension dependencies qualification failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "Extension dependencies: OK\n";
    return EXIT_SUCCESS;
}
