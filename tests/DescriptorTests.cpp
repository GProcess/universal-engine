#include <ue/Version.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::SVersion;

    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;

    static_assert(!std::is_default_constructible_v<SemanticTypeDescriptor>);
    static_assert(!std::is_default_constructible_v<RepresentationDescriptor>);

    static_assert(std::is_copy_constructible_v<SemanticTypeDescriptor>);
    static_assert(std::is_copy_constructible_v<RepresentationDescriptor>);

    static_assert(std::is_nothrow_move_constructible_v<SemanticTypeDescriptor>);
    static_assert(std::is_nothrow_move_constructible_v<RepresentationDescriptor>);

    static_assert(!std::is_copy_assignable_v<SemanticTypeDescriptor>);
    static_assert(!std::is_copy_assignable_v<RepresentationDescriptor>);

    static_assert(!std::is_move_assignable_v<SemanticTypeDescriptor>);
    static_assert(!std::is_move_assignable_v<RepresentationDescriptor>);

    template <typename DescriptorType>
    concept CRvalueIdAccessible =
        requires(DescriptorType&& descriptor) { std::move(descriptor).Id(); };

    template <typename DescriptorType>
    concept CRvalueSemanticIdAccessible =
        requires(DescriptorType&& descriptor) { std::move(descriptor).SemanticId(); };

    static_assert(!CRvalueIdAccessible<SemanticTypeDescriptor>);
    static_assert(!CRvalueIdAccessible<RepresentationDescriptor>);

    static_assert(!CRvalueSemanticIdAccessible<RepresentationDescriptor>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool MatchesVersion(SVersion version, SVersion expected) noexcept
    {
        return version.Major == expected.Major && version.Minor == expected.Minor &&
               version.Patch == expected.Patch;
    }

    bool TestSemanticDescriptor()
    {
        auto id = SemanticTypeId::Parse("example.duration");

        if (!Check(id.has_value(), "Semantic identity is valid"))
        {
            return false;
        }

        constexpr SVersion Version{1, 2, 3};

        const auto descriptor = SemanticTypeDescriptor::Create(*id, Version);

        if (!Check(descriptor.has_value(), "Semantic descriptor is created"))
        {
            return false;
        }

        *id = SemanticTypeId{};

        if (!Check(descriptor->HasValue(), "Descriptor owns its semantic identity") ||
            !Check(descriptor->Id().Text() == "example.duration",
                   "Descriptor preserves its canonical identity") ||
            !Check(MatchesVersion(descriptor->Version(), Version),
                   "Descriptor preserves its version"))
        {
            return false;
        }

        auto copied = *descriptor;
        const auto transferred = std::move(copied);

        return Check(!copied.HasValue(), "Moved semantic descriptor becomes empty") &&
               Check(transferred.HasValue(), "Transferred semantic descriptor remains valid") &&
               Check(transferred.Id() == descriptor->Id(),
                     "Transfer preserves semantic identity") &&
               Check(MatchesVersion(transferred.Version(), Version),
                     "Transfer preserves semantic version");
    }

    bool TestInvalidSemanticDescriptor()
    {
        const auto result = SemanticTypeDescriptor::Create(SemanticTypeId{}, {1, 0, 0});

        return Check(!result, "Empty semantic identity is rejected") &&
               Check(result.error() == std::make_error_code(std::errc::invalid_argument),
                     "Invalid semantic descriptor reports invalid argument");
    }

    bool TestExplicitZeroVersion()
    {
        const auto id = SemanticTypeId::Parse("example.experimental");

        if (!Check(id.has_value(), "Experimental identity is valid"))
        {
            return false;
        }

        const auto descriptor = SemanticTypeDescriptor::Create(*id, {0, 0, 0});

        return Check(descriptor.has_value(), "Explicit zero version is accepted") &&
               Check(MatchesVersion(descriptor->Version(), {0, 0, 0}), "Zero version is preserved");
    }

    bool TestRepresentationDescriptor()
    {
        const auto semanticId = SemanticTypeId::Parse("example.duration");

        const auto representationId = RepresentationId::Parse("example.milliseconds");

        if (!Check(semanticId && representationId, "Descriptor identities are valid"))
        {
            return false;
        }

        constexpr SVersion SemanticVersion{1, 2, 3};
        constexpr SVersion RepresentationVersion{4, 5, 6};

        auto semanticType = SemanticTypeDescriptor::Create(*semanticId, SemanticVersion);

        if (!Check(semanticType.has_value(), "Semantic descriptor is created"))
        {
            return false;
        }

        const auto representation = RepresentationDescriptor::Create(
            *representationId, RepresentationVersion, *semanticType);

        if (!Check(representation.has_value(), "Representation descriptor is created") ||
            !Check(representation->HasValue(),
                   "Representation descriptor contains both identities") ||
            !Check(representation->Id() == *representationId,
                   "Representation identity is preserved") ||
            !Check(representation->SemanticId() == *semanticId,
                   "Explicit semantic identity is preserved") ||
            !Check(MatchesVersion(representation->Version(), RepresentationVersion),
                   "Representation version is independent") ||
            !Check(MatchesVersion(representation->SemanticVersion(), SemanticVersion),
                   "Semantic version is preserved"))
        {
            return false;
        }

        {
            const auto transferred = std::move(*semanticType);

            if (!Check(transferred.HasValue() && !semanticType->HasValue(),
                       "Original semantic descriptor can be transferred"))
            {
                return false;
            }
        }

        if (!Check(representation->SemanticId() == *semanticId,
                   "Representation preserves its own semantic association"))
        {
            return false;
        }

        auto copied = *representation;
        const auto transferred = std::move(copied);

        return Check(!copied.HasValue(), "Moved representation descriptor becomes empty") &&
               Check(transferred.HasValue(), "Transferred representation remains valid") &&
               Check(transferred.Id() == *representationId,
                     "Transfer preserves representation identity") &&
               Check(transferred.SemanticId() == *semanticId,
                     "Transfer preserves semantic association") &&
               Check(MatchesVersion(transferred.Version(), RepresentationVersion),
                     "Transfer preserves representation version") &&
               Check(MatchesVersion(transferred.SemanticVersion(), SemanticVersion),
                     "Transfer preserves semantic version");
    }

    bool TestInvalidRepresentationDescriptor()
    {
        const auto semanticId = SemanticTypeId::Parse("example.duration");

        const auto representationId = RepresentationId::Parse("example.milliseconds");

        if (!Check(semanticId && representationId, "Descriptor identities are valid"))
        {
            return false;
        }

        auto semanticType = SemanticTypeDescriptor::Create(*semanticId, {1, 0, 0});

        if (!Check(semanticType.has_value(), "Semantic descriptor is created"))
        {
            return false;
        }

        const auto invalidRepresentation =
            RepresentationDescriptor::Create(RepresentationId{}, {1, 0, 0}, *semanticType);

        if (!Check(!invalidRepresentation, "Empty representation identity is rejected") ||
            !Check(invalidRepresentation.error() ==
                       std::make_error_code(std::errc::invalid_argument),
                   "Invalid representation reports invalid argument"))
        {
            return false;
        }

        const auto transferred = std::move(*semanticType);

        if (!Check(transferred.HasValue() && !semanticType->HasValue(),
                   "Moved-from semantic descriptor is empty"))
        {
            return false;
        }

        const auto invalidAssociation =
            RepresentationDescriptor::Create(*representationId, {1, 0, 0}, *semanticType);

        return Check(!invalidAssociation, "Empty semantic association is rejected") &&
               Check(invalidAssociation.error() ==
                         std::make_error_code(std::errc::invalid_argument),
                     "Invalid association reports invalid argument");
    }

    bool TestMultipleRepresentations()
    {
        const auto semanticId = SemanticTypeId::Parse("example.duration");

        const auto firstId = RepresentationId::Parse("example.milliseconds");

        const auto secondId = RepresentationId::Parse("external.duration_text");

        if (!Check(semanticId && firstId && secondId, "All identities are valid"))
        {
            return false;
        }

        const auto semanticType = SemanticTypeDescriptor::Create(*semanticId, {1, 0, 0});

        if (!Check(semanticType.has_value(), "Semantic descriptor is created"))
        {
            return false;
        }

        const auto first = RepresentationDescriptor::Create(*firstId, {1, 0, 0}, *semanticType);

        const auto second = RepresentationDescriptor::Create(*secondId, {2, 0, 0}, *semanticType);

        if (!Check(first && second, "Multiple representations are supported"))
        {
            return false;
        }

        return Check(first->Id() != second->Id(), "Representations retain distinct identities") &&
               Check(first->SemanticId() == second->SemanticId(),
                     "Representations share a semantic identity") &&
               Check(MatchesVersion(first->SemanticVersion(), second->SemanticVersion()),
                     "Representations reference the same semantic version") &&
               Check(!MatchesVersion(first->Version(), second->Version()),
                     "Representation versions evolve independently");
    }
} // namespace

int main()
{
    const bool semanticPassed = TestSemanticDescriptor();
    const bool invalidSemanticPassed = TestInvalidSemanticDescriptor();
    const bool zeroVersionPassed = TestExplicitZeroVersion();
    const bool representationPassed = TestRepresentationDescriptor();
    const bool invalidRepresentationPassed = TestInvalidRepresentationDescriptor();
    const bool multiplePassed = TestMultipleRepresentations();

    std::cout << "SemanticTypeDescriptor: size=" << sizeof(SemanticTypeDescriptor)
              << ", alignment=" << alignof(SemanticTypeDescriptor) << " bytes\n";

    std::cout << "RepresentationDescriptor: size=" << sizeof(RepresentationDescriptor)
              << ", alignment=" << alignof(RepresentationDescriptor) << " bytes\n";

    if (!semanticPassed || !invalidSemanticPassed || !zeroVersionPassed || !representationPassed ||
        !invalidRepresentationPassed || !multiplePassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All descriptor tests passed.\n";

    return EXIT_SUCCESS;
}
