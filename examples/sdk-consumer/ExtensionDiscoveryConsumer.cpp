#include <ue/extension/Trust.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <type_traits>
#include <utility>

namespace
{
    using namespace ue::extension;
    constexpr std::string_view Digest =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    constexpr std::string_view OtherDigest =
        "1123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    constexpr std::string_view Declaration =
        "schema=1\nid=demo.native_extension\nversion=3.2.1\nabi=1.0,2.1\n"
        "sha256=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\n";

    static_assert(!std::is_copy_constructible_v<ExtensionMetadata>);
    static_assert(std::is_nothrow_move_constructible_v<ExtensionMetadata>);
    static_assert(!std::is_copy_constructible_v<TrustAssessment>);
    static_assert(IsSha256Hex(Digest));

    struct SPolicyProbe
    {
        unsigned Calls = 0;
        ETrustDecision Decision = ETrustDecision::Approved;
    };

    ETrustDecision Policy(const ExtensionMetadata& candidate, const SHostEvidence& evidence,
                          void* context) noexcept
    {
        auto& probe = *static_cast<SPolicyProbe*>(context);
        ++probe.Calls;
        if (candidate.Id().Text() != "demo.native_extension" ||
            evidence.ObservedSha256 != Digest)
        {
            return ETrustDecision::Denied;
        }
        return probe.Decision;
    }

    std::string Change(std::string_view from, std::string_view to)
    {
        std::string result{Declaration};
        result.replace(result.find(from), from.size(), to);
        return result;
    }

    bool Reject(std::string_view text, EMetadataError error)
    {
        const auto result = DiscoverExtension(text);
        return !result && result.error() == error;
    }

    bool TestMetadata()
    {
        std::string source{Declaration};
        auto metadata = DiscoverExtension(source);
        if (!metadata)
        {
            return false;
        }
        source.assign("changed");
        const auto version = metadata->Version();
        if (metadata->Id().Text() != "demo.native_extension" || version.Major != 3 ||
            version.Minor != 2 || version.Patch != 1 || metadata->Schema() != 1 ||
            metadata->DeclaredSha256() != Digest || metadata->AbiVersions().size() != 2 ||
            metadata->AbiVersions()[0] != ue::abi::AbiV1 ||
            metadata->AbiVersions()[1] != ue::abi::SAbiVersion{2, 1})
        {
            return false;
        }

        using enum EMetadataError;
        if (!Reject(std::string(MaxMetadataBytes + 1, 'x'), SizeLimit) ||
            !Reject("", Malformed) || !Reject(Change("schema=1", "schema=2"), UnsupportedSchema) ||
            !Reject(Change("schema=1", "schema=01"), Malformed) ||
            !Reject(Change("demo.native_extension", "demo..bad"), InvalidIdentity) ||
            !Reject(Change("demo.native_extension", "Demo.bad"), InvalidIdentity) ||
            !Reject(Change("demo.native_extension", "a." + std::string(254, 'b')), InvalidIdentity) ||
            !Reject(Change("3.2.1", "4294967296.0.0"), Malformed) ||
            !Reject(Change("3.2.1", "03.2.1"), Malformed) ||
            !Reject(Change("3.2.1", "3.2.1.0"), Malformed) ||
            !Reject(Change("3.2.1", "+3.2.1"), Malformed) ||
            !Reject(Change("1.0,2.1", "1.0,1.0"), InvalidAbiVersions) ||
            !Reject(Change("1.0,2.1", "0.0"), InvalidAbiVersions) ||
            !Reject(Change("1.0,2.1", "1.0,"), InvalidAbiVersions) ||
            !Reject(Change("1.0,2.1", "1.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0,9.0"),
                    InvalidAbiVersions) ||
            !Reject(Change(Digest, "bad"), InvalidDigest) ||
            !Reject(Change(Digest, "A123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"),
                    InvalidDigest) ||
            !Reject(Change("version=", "id=demo.native_extension\nversion="), Malformed) ||
            !Reject(Change("abi=", "unknown=x\nabi="), Malformed) ||
            !Reject(Declaration.substr(0, Declaration.size() - 1), Malformed) ||
            !Reject(std::string(Declaration) + "extra=x\n", Malformed))
        {
            return false;
        }

        const auto maxId = Change("demo.native_extension", "a." + std::string(253, 'b'));
        const auto maxVersions = Change("1.0,2.1", "1.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0");
        const auto maxVersion = Change("3.2.1", "4294967295.0.0");
        if (!DiscoverExtension(maxId) || !DiscoverExtension(maxVersions) ||
            !DiscoverExtension(maxVersion))
        {
            return false;
        }

        const std::array versions{ue::abi::AbiV1, ue::abi::SAbiVersion{2, 1}};
        auto typed = ExtensionMetadata::Create(1, "demo.native_extension", {3, 2, 1},
                                               versions, Digest);
        if (!typed || !metadata->Matches(*typed))
        {
            return false;
        }
        auto moved = std::move(*metadata);
        return moved.HasValue() && !metadata->HasValue() && metadata->AbiVersions().empty() &&
               metadata->DeclaredSha256().empty() && moved.Matches(*typed);
    }

    bool TestTrust()
    {
        auto observed = DiscoverExtension(Declaration);
        if (!observed)
        {
            return false;
        }

        SPolicyProbe probe;
        const STrustPolicy policy{&Policy, &probe};
        const SHostEvidence evidence{&*observed, Digest};
        using enum ETrustDecision;
        using enum ETrustReason;

        const auto check = [&](const SHostEvidence& supplied, STrustPolicy evaluator,
                               ETrustDecision decision, ETrustReason reason,
                               unsigned calls, std::string_view declaration = Declaration)
        {
            auto candidate = DiscoverExtension(declaration);
            if (!candidate)
            {
                return false;
            }
            const auto assessment =
                TrustAssessment::Evaluate(std::move(*candidate), supplied, evaluator);
            return assessment.Decision() == decision && assessment.Reason() == reason &&
                   assessment.IsApproved() == (decision == Approved) &&
                   assessment.Candidate().HasValue() && probe.Calls == calls;
        };

        if (!check({}, policy, Undetermined, MissingEvidence, 0) ||
            !check({&*observed, {}}, policy, Undetermined, MissingEvidence, 0) ||
            !check({&*observed, OtherDigest}, policy, Denied, ArtifactMismatch, 0) ||
            !check({&*observed, "bad"}, policy, Denied, ArtifactMismatch, 0) ||
            !check(evidence, policy, Denied, MetadataMismatch, 0,
                   Change("demo.native_extension", "demo.other")) ||
            !check(evidence, policy, Denied, MetadataMismatch, 0, Change("3.2.1", "3.2.2")) ||
            !check(evidence, policy, Denied, MetadataMismatch, 0, Change("1.0,2.1", "2.1,1.0")) ||
            !check(evidence, policy, Denied, MetadataMismatch, 0, Change(Digest, OtherDigest)) ||
            !check(evidence, {}, Undetermined, MissingPolicy, 0) ||
            !check(evidence, policy, Approved, PolicyDecision, 1))
        {
            return false;
        }

        probe.Decision = Denied;
        if (!check(evidence, policy, Denied, PolicyDecision, 2))
        {
            return false;
        }
        probe.Decision = Undetermined;
        if (!check(evidence, policy, Undetermined, PolicyDecision, 3))
        {
            return false;
        }
        probe.Decision = static_cast<ETrustDecision>(99);
        if (!check(evidence, policy, Undetermined, InvalidPolicyDecision, 4))
        {
            return false;
        }

        auto candidate = DiscoverExtension(Declaration);
        if (!candidate)
        {
            return false;
        }
        probe.Decision = Approved;
        auto assessment = TrustAssessment::Evaluate(std::move(*candidate), evidence, policy);
        auto moved = std::move(assessment);
        const auto invalid = TrustAssessment::Evaluate(std::move(*candidate), evidence, policy);
        auto discardedObservation = std::move(*observed);
        if (!discardedObservation.HasValue() || observed->HasValue())
        {
            return false;
        }
        return moved.IsApproved() && moved.Candidate().Id().Text() == "demo.native_extension" &&
               moved.Candidate().DeclaredSha256() == Digest && !assessment.IsApproved() &&
               assessment.Reason() == InvalidCandidate && !invalid.IsApproved() &&
               invalid.Reason() == InvalidCandidate && probe.Calls == 5;
    }
} // namespace

int main()
{
    if (!TestMetadata() || !TestTrust())
    {
        std::cerr << "Extension discovery and trust qualification failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "Extension discovery, metadata and trust: OK\n";
    return EXIT_SUCCESS;
}
