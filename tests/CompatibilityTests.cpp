#include <ue/Version.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::SVersion;

    using ue::information::CompareRepresentations;
    using ue::information::ECompatibility;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SRepresentationComparison;
    using ue::information::VersionsEqual;

    static_assert(ECompatibility{} == ECompatibility::Undetermined);

    static_assert(std::is_trivially_copyable_v<SRepresentationComparison>);

    static_assert(VersionsEqual({0, 0, 0}, {0, 0, 0}));
    static_assert(VersionsEqual({1, 2, 3}, {1, 2, 3}));

    static_assert(!VersionsEqual({1, 2, 3}, {2, 2, 3}));
    static_assert(!VersionsEqual({1, 2, 3}, {1, 3, 3}));
    static_assert(!VersionsEqual({1, 2, 3}, {1, 2, 4}));

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType>
    NativeRepresentation MakeAssociation(std::string_view semantic = "example.duration",
                                         std::string_view representation = "example.milliseconds",
                                         SVersion semanticVersion = {1, 0, 0},
                                         SVersion representationVersion = {1, 0, 0})
    {
        const auto semanticType =
            SemanticTypeDescriptor::Create(SemanticTypeId::Parse(semantic).value(), semanticVersion)
                .value();

        return NativeRepresentation::Create<ValueType>(
                   RepresentationDescriptor::Create(RepresentationId::Parse(representation).value(),
                                                    representationVersion, semanticType)
                       .value())
            .value();
    }

    bool TestDefaultComparison()
    {
        const SRepresentationComparison comparison;

        return Check(!comparison.SameAssociation,
                     "Default comparison establishes no association") &&
               Check(!comparison.HasMatchingMetadata(),
                     "Default comparison establishes no metadata match") &&
               Check(comparison.NativeCompatibility == ECompatibility::Undetermined,
                     "Default native compatibility is undetermined") &&
               Check(comparison.DirectCompatibility == ECompatibility::Undetermined,
                     "Default direct compatibility is undetermined");
    }

    bool TestSameAssociation()
    {
        const auto association = MakeAssociation<int>();

        const auto result = CompareRepresentations(association, association);

        if (!Check(result.has_value(), "Comparison succeeds"))
        {
            return false;
        }

        return Check(result->SameAssociation, "Same definition is recognized") &&
               Check(result->HasMatchingMetadata(), "All metadata matches") &&
               Check(result->NativeCompatibility == ECompatibility::Compatible,
                     "Native compatibility is established") &&
               Check(result->DirectCompatibility == ECompatibility::Compatible,
                     "Direct representation compatibility is established");
    }

    bool TestIndependentAssociations()
    {
        const auto source = MakeAssociation<int>();
        const auto target = MakeAssociation<int>();

        const auto copied = source;

        const auto independentResult = CompareRepresentations(source, target);

        const auto copiedResult = CompareRepresentations(source, copied);

        if (!Check(independentResult && copiedResult, "Independent comparisons succeed"))
        {
            return false;
        }

        return Check(!independentResult->SameAssociation,
                     "Independent definitions remain distinct") &&
               Check(independentResult->HasMatchingMetadata(),
                     "Independent metadata can match exactly") &&
               Check(independentResult->NativeCompatibility == ECompatibility::Compatible,
                     "Native types match") &&
               Check(independentResult->DirectCompatibility == ECompatibility::Undetermined,
                     "Metadata equality does not prove compatibility") &&
               Check(!copiedResult->SameAssociation,
                     "Copied definitions remain distinct instances") &&
               Check(copiedResult->HasMatchingMetadata(), "Copied metadata is preserved") &&
               Check(copiedResult->DirectCompatibility == ECompatibility::Undetermined,
                     "Independent copies require explicit compatibility");
    }

    bool TestDifferentSemanticIdentity()
    {
        const auto source = MakeAssociation<int>();

        const auto target = MakeAssociation<int>("example.temperature", "example.milliseconds");

        const auto result = CompareRepresentations(source, target);

        if (!Check(result.has_value(), "Comparison succeeds"))
        {
            return false;
        }

        return Check(!result->SemanticIdentityMatches,
                     "Different semantic identities are distinguished") &&
               Check(result->SemanticVersionMatches,
                     "Numeric version equality remains independent") &&
               Check(result->RepresentationIdentityMatches,
                     "Representation text can match independently") &&
               Check(result->RepresentationVersionMatches,
                     "Representation version numbers match") &&
               Check(!result->HasMatchingMetadata(), "Complete metadata does not match") &&
               Check(result->NativeCompatibility == ECompatibility::Compatible,
                     "Native equality does not imply semantic equality") &&
               Check(result->DirectCompatibility == ECompatibility::Undetermined,
                     "Semantic compatibility is not inferred");
    }

    bool TestDifferentRepresentationIdentity()
    {
        const auto source = MakeAssociation<int>();

        const auto target = MakeAssociation<int>("example.duration", "example.seconds");

        const auto result = CompareRepresentations(source, target);

        if (!Check(result.has_value(), "Comparison succeeds"))
        {
            return false;
        }

        return Check(result->SemanticIdentityMatches, "Semantic identity matches") &&
               Check(result->SemanticVersionMatches, "Semantic version matches") &&
               Check(!result->RepresentationIdentityMatches,
                     "Different representations are distinguished") &&
               Check(!result->HasMatchingMetadata(), "Representation metadata does not match") &&
               Check(result->DirectCompatibility == ECompatibility::Undetermined,
                     "Matching semantics do not prove direct compatibility");
    }

    bool TestIndependentVersions()
    {
        const auto source = MakeAssociation<int>();

        const auto semanticRevision =
            MakeAssociation<int>("example.duration", "example.milliseconds", {1, 1, 0}, {1, 0, 0});

        const auto representationRevision =
            MakeAssociation<int>("example.duration", "example.milliseconds", {1, 0, 0}, {2, 0, 0});

        const auto first = CompareRepresentations(source, semanticRevision);

        const auto second = CompareRepresentations(source, representationRevision);

        if (!Check(first && second, "Version comparisons succeed"))
        {
            return false;
        }

        return Check(first->SemanticIdentityMatches && first->RepresentationIdentityMatches,
                     "Identity remains independent of version") &&
               Check(!first->SemanticVersionMatches && first->RepresentationVersionMatches,
                     "Semantic version is compared independently") &&
               Check(second->SemanticVersionMatches && !second->RepresentationVersionMatches,
                     "Representation version is compared independently") &&
               Check(!first->HasMatchingMetadata() && !second->HasMatchingMetadata(),
                     "Version differences prevent complete metadata equality") &&
               Check(first->DirectCompatibility == ECompatibility::Undetermined &&
                         second->DirectCompatibility == ECompatibility::Undetermined,
                     "Version compatibility is not inferred");
    }

    bool TestDifferentNativeTypes()
    {
        const auto source = MakeAssociation<int>();
        const auto target = MakeAssociation<double>();

        const auto result = CompareRepresentations(source, target);

        if (!Check(result.has_value(), "Comparison succeeds"))
        {
            return false;
        }

        return Check(result->HasMatchingMetadata(), "Metadata can match across native types") &&
               Check(result->NativeCompatibility == ECompatibility::Incompatible,
                     "Different native types are not exactly compatible") &&
               Check(result->DirectCompatibility == ECompatibility::Incompatible,
                     "Different native types require adaptation");
    }

    bool TestNativeArrays()
    {
        const auto source = MakeAssociation<int[3]>();
        const auto target = MakeAssociation<int[2]>();
        const auto pointer = MakeAssociation<int*>();

        const auto extentResult = CompareRepresentations(source, target);

        const auto pointerResult = CompareRepresentations(source, pointer);

        if (!Check(extentResult && pointerResult, "Array comparisons succeed"))
        {
            return false;
        }

        return Check(extentResult->NativeCompatibility == ECompatibility::Incompatible,
                     "Different array extents remain incompatible") &&
               Check(pointerResult->NativeCompatibility == ECompatibility::Incompatible,
                     "Arrays are not treated as native pointers");
    }

    bool TestInvalidAssociations()
    {
        auto source = MakeAssociation<int>();

        const auto target = std::move(source);

        if (!Check(target.HasValue() && !source.HasValue(), "Moved-from association is invalid"))
        {
            return false;
        }

        const auto invalidSource = CompareRepresentations(source, target);

        const auto invalidTarget = CompareRepresentations(target, source);

        const auto bothInvalid = CompareRepresentations(source, source);

        const auto expectedError = std::make_error_code(std::errc::invalid_argument);

        return Check(!invalidSource && invalidSource.error() == expectedError,
                     "Invalid source is rejected") &&
               Check(!invalidTarget && invalidTarget.error() == expectedError,
                     "Invalid target is rejected") &&
               Check(!bothInvalid && bothInvalid.error() == expectedError,
                     "Invalid association cannot match itself");
    }
} // namespace

int main()
{
    const bool defaultPassed = TestDefaultComparison();
    const bool samePassed = TestSameAssociation();
    const bool independentPassed = TestIndependentAssociations();
    const bool semanticPassed = TestDifferentSemanticIdentity();
    const bool representationPassed = TestDifferentRepresentationIdentity();
    const bool versionsPassed = TestIndependentVersions();
    const bool nativePassed = TestDifferentNativeTypes();
    const bool arraysPassed = TestNativeArrays();
    const bool invalidPassed = TestInvalidAssociations();

    std::cout << "SRepresentationComparison: size=" << sizeof(SRepresentationComparison)
              << ", alignment=" << alignof(SRepresentationComparison) << " bytes\n";

    std::cout << "ECompatibility: size=" << sizeof(ECompatibility)
              << ", alignment=" << alignof(ECompatibility) << " bytes\n";

    if (!defaultPassed || !samePassed || !independentPassed || !semanticPassed ||
        !representationPassed || !versionsPassed || !nativePassed || !arraysPassed ||
        !invalidPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All compatibility tests passed.\n";

    return EXIT_SUCCESS;
}
