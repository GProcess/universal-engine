#include <ue/information/Identity.hpp>

#include <concepts>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::information::ContractId;
    using ue::information::ContributionId;
    using ue::information::ContributionKindId;
    using ue::information::ConversionId;
    using ue::information::ExtensionId;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeId;

    template <typename LeftType, typename RightType>
    concept CEqualityComparable =
        requires(const LeftType& left, const RightType& right) { left == right; };

    template <typename IdentityType>
    concept CRvalueTextAccessible =
        requires(IdentityType&& identity) { std::move(identity).Text(); };

    static_assert(!std::same_as<SemanticTypeId, RepresentationId>);

    static_assert(!CEqualityComparable<SemanticTypeId, RepresentationId>);

    static_assert(!std::is_constructible_v<SemanticTypeId, RepresentationId>);
    static_assert(!std::is_constructible_v<RepresentationId, SemanticTypeId>);

    static_assert(!std::is_constructible_v<SemanticTypeId, std::string_view>);
    static_assert(!std::is_constructible_v<RepresentationId, std::string_view>);

    static_assert(std::totally_ordered<SemanticTypeId>);
    static_assert(std::totally_ordered<RepresentationId>);

    static_assert(std::is_nothrow_move_constructible_v<SemanticTypeId>);
    static_assert(std::is_nothrow_move_constructible_v<RepresentationId>);

    static_assert(std::is_nothrow_move_assignable_v<SemanticTypeId>);
    static_assert(std::is_nothrow_move_assignable_v<RepresentationId>);

    static_assert(!CRvalueTextAccessible<SemanticTypeId>);
    static_assert(!CRvalueTextAccessible<RepresentationId>);

    static_assert(!std::same_as<ConversionId, SemanticTypeId>);
    static_assert(!std::same_as<ConversionId, RepresentationId>);

    static_assert(!CEqualityComparable<ConversionId, SemanticTypeId>);

    static_assert(!CEqualityComparable<ConversionId, RepresentationId>);

    static_assert(std::totally_ordered<ConversionId>);
    static_assert(std::is_nothrow_move_constructible_v<ConversionId>);
    static_assert(!CRvalueTextAccessible<ConversionId>);

    static_assert(!std::same_as<ContractId, SemanticTypeId>);
    static_assert(!std::same_as<ContractId, RepresentationId>);
    static_assert(!std::same_as<ContractId, ConversionId>);

    static_assert(!CEqualityComparable<ContractId, SemanticTypeId>);
    static_assert(!CEqualityComparable<ContractId, RepresentationId>);
    static_assert(!CEqualityComparable<ContractId, ConversionId>);

    static_assert(!CEqualityComparable<SemanticTypeId, ContractId>);
    static_assert(!CEqualityComparable<RepresentationId, ContractId>);
    static_assert(!CEqualityComparable<ConversionId, ContractId>);

    static_assert(!std::is_constructible_v<ContractId, SemanticTypeId>);
    static_assert(!std::is_constructible_v<ContractId, RepresentationId>);
    static_assert(!std::is_constructible_v<ContractId, ConversionId>);

    static_assert(!std::is_constructible_v<SemanticTypeId, ContractId>);
    static_assert(!std::is_constructible_v<RepresentationId, ContractId>);
    static_assert(!std::is_constructible_v<ConversionId, ContractId>);

    static_assert(!std::is_constructible_v<ContractId, std::string_view>);

    static_assert(std::totally_ordered<ContractId>);

    static_assert(std::is_nothrow_default_constructible_v<ContractId>);

    static_assert(std::is_copy_constructible_v<ContractId>);
    static_assert(std::is_copy_assignable_v<ContractId>);

    static_assert(std::is_nothrow_move_constructible_v<ContractId>);
    static_assert(std::is_nothrow_move_assignable_v<ContractId>);

    static_assert(!CRvalueTextAccessible<ContractId>);

    template <typename LeftType, typename RightType>
    concept CIndependentIdentity =
        !std::same_as<LeftType, RightType> && !CEqualityComparable<LeftType, RightType> &&
        !CEqualityComparable<RightType, LeftType> &&
        !std::is_constructible_v<LeftType, RightType> &&
        !std::is_constructible_v<RightType, LeftType>;

    static_assert(CIndependentIdentity<ContributionId, ExtensionId>);
    static_assert(CIndependentIdentity<ContributionId, ContributionKindId>);
    static_assert(CIndependentIdentity<ExtensionId, ContributionKindId>);

    static_assert(CIndependentIdentity<ContributionId, ContractId>);
    static_assert(CIndependentIdentity<ExtensionId, ContractId>);
    static_assert(CIndependentIdentity<ContributionKindId, ContractId>);

    static_assert(std::totally_ordered<ContributionId>);
    static_assert(std::totally_ordered<ExtensionId>);
    static_assert(std::totally_ordered<ContributionKindId>);

    static_assert(std::is_nothrow_move_constructible_v<ContributionId>);
    static_assert(std::is_nothrow_move_constructible_v<ExtensionId>);
    static_assert(std::is_nothrow_move_constructible_v<ContributionKindId>);

    static_assert(!CRvalueTextAccessible<ContributionId>);
    static_assert(!CRvalueTextAccessible<ExtensionId>);
    static_assert(!CRvalueTextAccessible<ContributionKindId>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename IdentityType> bool TestEmptyIdentity()
    {
        const IdentityType identity;

        return Check(!identity.HasValue(), "Empty identity has no value") &&
               Check(identity.Text().empty(), "Empty identity has no text");
    }

    template <typename IdentityType> bool TestValidIdentities()
    {
        constexpr std::string_view ValidIdentities[]{
            "a.b",
            "ue.core.duration",
            "org.example.geometry.point",
            "org.example.point_3d",
            "example.type2",
            "example.custom_representation",
            "a.b.c.d.e.f",
        };

        for (const auto text : ValidIdentities)
        {
            const auto identity = IdentityType::Parse(text);

            if (!Check(identity.has_value(), "Canonical identity is accepted") ||
                !Check(identity->HasValue(), "Parsed identity is not empty") ||
                !Check(identity->Text() == text, "Canonical text is preserved"))
            {
                return false;
            }
        }

        return true;
    }

    template <typename IdentityType> bool TestInvalidIdentities()
    {
        constexpr std::string_view InvalidIdentities[]{
            "",
            "a",
            ".a",
            "a.",
            "a..b",
            "a.b..c",
            "UE.core.duration",
            "ue.Core.duration",
            "a.1b",
            "a._b",
            "a.b-c",
            "a.b/c",
            "a.b:c",
            "a.b c",
            " a.b",
            "a.b ",
            "a.b\n",
            "a.b\t",
            "a.\xC3\xA9",
            std::string_view{"a.b\0c", 5},
        };

        for (const auto text : InvalidIdentities)
        {
            const auto identity = IdentityType::Parse(text);

            if (!Check(!identity, "Invalid identity is rejected") ||
                !Check(identity.error() == std::make_error_code(std::errc::invalid_argument),
                       "Invalid identity reports invalid argument"))
            {
                return false;
            }
        }

        return true;
    }

    template <typename IdentityType> bool TestIdentityComparison()
    {
        const auto first = IdentityType::Parse("example.alpha");
        const auto equal = IdentityType::Parse("example.alpha");
        const auto second = IdentityType::Parse("example.beta");

        if (!Check(first && equal && second, "Comparison identities are valid"))
        {
            return false;
        }

        return Check(*first == *equal, "Equal canonical text establishes equality") &&
               Check(*first != *second, "Different canonical text establishes inequality") &&
               Check(*first < *second, "Identities support lexical ordering") &&
               Check(*second > *first, "Identity ordering is consistent");
    }

    template <typename IdentityType> bool TestIdentityOwnership()
    {
        std::string source{"example.original"};

        auto parsed = IdentityType::Parse(source);

        if (!Check(parsed.has_value(), "Owned identity can be parsed"))
        {
            return false;
        }

        source[0] = 'x';

        if (!Check(parsed->Text() == "example.original", "Identity owns its canonical text"))
        {
            return false;
        }

        auto copied = *parsed;

        if (!Check(copied == *parsed, "Copy preserves identity"))
        {
            return false;
        }

        auto transferred = std::move(copied);

        if (!Check(!copied.HasValue() && copied.Text().empty(),
                   "Move construction empties the source") ||
            !Check(transferred == *parsed, "Move construction preserves identity"))
        {
            return false;
        }

        IdentityType assigned;

        assigned = transferred;

        if (!Check(assigned == transferred, "Copy assignment preserves identity"))
        {
            return false;
        }

        assigned = std::move(transferred);

        return Check(!transferred.HasValue(), "Move assignment empties the source") &&
               Check(assigned == *parsed, "Move assignment preserves identity");
    }

    template <typename IdentityType> bool TestExtendedIdentity()
    {
        std::string longIdentity{"example."};

        longIdentity.append(4096, 'a');

        const auto longResult = IdentityType::Parse(longIdentity);

        if (!Check(longResult.has_value(), "Long canonical identity is accepted") ||
            !Check(longResult->Text() == longIdentity, "Long canonical identity is preserved"))
        {
            return false;
        }

        std::string deepIdentity{"example"};

        for (int i = 0; i < 128; ++i)
        {
            deepIdentity += ".segment";
        }

        const auto deepResult = IdentityType::Parse(deepIdentity);

        return Check(deepResult.has_value(), "Deep canonical identity is accepted") &&
               Check(deepResult->Text() == deepIdentity, "Deep canonical identity is preserved");
    }

    template <typename IdentityType> bool TestIdentityCategory()
    {
        const bool emptyPassed = TestEmptyIdentity<IdentityType>();
        const bool validPassed = TestValidIdentities<IdentityType>();
        const bool invalidPassed = TestInvalidIdentities<IdentityType>();
        const bool comparisonPassed = TestIdentityComparison<IdentityType>();
        const bool ownershipPassed = TestIdentityOwnership<IdentityType>();
        const bool extendedPassed = TestExtendedIdentity<IdentityType>();

        return emptyPassed && validPassed && invalidPassed && comparisonPassed && ownershipPassed &&
               extendedPassed;
    }
} // namespace

int main()
{
    const bool semanticPassed = TestIdentityCategory<SemanticTypeId>();

    const bool representationPassed = TestIdentityCategory<RepresentationId>();

    const bool conversionPassed = TestIdentityCategory<ConversionId>();

    const bool contractPassed = TestIdentityCategory<ContractId>();

    const bool contributionPassed = TestIdentityCategory<ContributionId>();
    const bool extensionPassed = TestIdentityCategory<ExtensionId>();
    const bool kindPassed = TestIdentityCategory<ContributionKindId>();

    std::cout << "SemanticTypeId: size=" << sizeof(SemanticTypeId)
              << ", alignment=" << alignof(SemanticTypeId) << " bytes\n";

    std::cout << "RepresentationId: size=" << sizeof(RepresentationId)
              << ", alignment=" << alignof(RepresentationId) << " bytes\n";

    std::cout << "ConversionId: size=" << sizeof(ConversionId)
              << ", alignment=" << alignof(ConversionId) << " bytes\n";

    std::cout << "ContractId: size=" << sizeof(ContractId) << ", alignment=" << alignof(ContractId)
              << " bytes\n";

    std::cout << "ContributionId: size=" << sizeof(ContributionId)
              << ", alignment=" << alignof(ContributionId) << " bytes\n";

    std::cout << "ExtensionId: size=" << sizeof(ExtensionId)
              << ", alignment=" << alignof(ExtensionId) << " bytes\n";

    std::cout << "ContributionKindId: size=" << sizeof(ContributionKindId)
              << ", alignment=" << alignof(ContributionKindId) << " bytes\n";

    if (!semanticPassed || !representationPassed || !conversionPassed || !contractPassed ||
        !contributionPassed || !extensionPassed || !kindPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All identity tests passed.\n";

    return EXIT_SUCCESS;
}
