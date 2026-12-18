#include <ue/Version.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/ConversionDescriptor.hpp>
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

    using ue::information::ConversionDescriptor;
    using ue::information::ConversionId;
    using ue::information::EConversionPreservation;
    using ue::information::EConversionReversibility;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SConversionGuarantees;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::VersionsEqual;

    template <typename AssociationType>
    concept CRvalueSourceAccepted =
        requires(ConversionId id, AssociationType&& source, const NativeRepresentation& target) {
            ConversionDescriptor::Create(std::move(id), SVersion{}, std::move(source), target);
        };

    template <typename AssociationType>
    concept CRvalueTargetAccepted =
        requires(ConversionId id, const NativeRepresentation& source, AssociationType&& target) {
            ConversionDescriptor::Create(std::move(id), SVersion{}, source, std::move(target));
        };

    template <typename DescriptorType>
    concept CRvalueIdAccessible =
        requires(DescriptorType&& descriptor) { std::move(descriptor).Id(); };

    static_assert(!std::is_default_constructible_v<ConversionDescriptor>);

    static_assert(std::is_copy_constructible_v<ConversionDescriptor>);

    static_assert(std::is_nothrow_move_constructible_v<ConversionDescriptor>);

    static_assert(!std::is_copy_assignable_v<ConversionDescriptor>);

    static_assert(!std::is_move_assignable_v<ConversionDescriptor>);

    static_assert(std::is_trivially_copyable_v<SConversionGuarantees>);

    static_assert(!CRvalueSourceAccepted<NativeRepresentation>);

    static_assert(!CRvalueTargetAccepted<NativeRepresentation>);

    static_assert(!CRvalueSourceAccepted<const NativeRepresentation>);

    static_assert(!CRvalueTargetAccepted<const NativeRepresentation>);

    static_assert(!CRvalueIdAccessible<ConversionDescriptor>);

    static_assert(SConversionGuarantees{}.IsValid());

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType>
    NativeRepresentation MakeAssociation(std::string_view representation,
                                         std::string_view semantic = "example.duration")
    {
        const auto semanticType =
            SemanticTypeDescriptor::Create(SemanticTypeId::Parse(semantic).value(), {1, 0, 0})
                .value();

        return NativeRepresentation::Create<ValueType>(
                   RepresentationDescriptor::Create(RepresentationId::Parse(representation).value(),
                                                    {1, 0, 0}, semanticType)
                       .value())
            .value();
    }

    bool TestDefinition()
    {
        const auto source = MakeAssociation<int>("example.milliseconds");

        const auto target = MakeAssociation<double>("example.seconds");

        const auto identity = ConversionId::Parse("example.milliseconds_to_seconds").value();

        const SConversionGuarantees guarantees{EConversionPreservation::Conditional,
                                               EConversionReversibility::Conditional};

        const auto definition =
            ConversionDescriptor::Create(identity, {2, 3, 4}, source, target, guarantees);

        if (!Check(definition.has_value(), "Conversion definition is created"))
        {
            return false;
        }

        return Check(definition->HasValue(), "Definition has a valid identity") &&
               Check(definition->Id() == identity, "Conversion identity is preserved") &&
               Check(VersionsEqual(definition->Version(), {2, 3, 4}),
                     "Conversion version is independent") &&
               Check(definition->Source() == &source, "Source association is borrowed") &&
               Check(definition->Target() == &target, "Target association is borrowed") &&
               Check(definition->Guarantees().Preservation == EConversionPreservation::Conditional,
                     "Preservation declaration is retained") &&
               Check(definition->Guarantees().Reversibility ==
                         EConversionReversibility::Conditional,
                     "Reversibility declaration is retained");
    }

    bool TestDefaultGuarantees()
    {
        const auto source = MakeAssociation<int>("example.milliseconds");

        const auto target = MakeAssociation<double>("example.seconds");

        const auto definition = ConversionDescriptor::Create(
            ConversionId::Parse("example.duration_conversion").value(), {0, 0, 0}, source, target);

        if (!Check(definition.has_value(), "Unknown guarantees are representable"))
        {
            return false;
        }

        return Check(definition->Guarantees().Preservation == EConversionPreservation::Undetermined,
                     "Preservation is not assumed") &&
               Check(definition->Guarantees().Reversibility ==
                         EConversionReversibility::Undetermined,
                     "Reversibility is not assumed") &&
               Check(VersionsEqual(definition->Version(), {0, 0, 0}),
                     "Explicit zero version is supported");
    }

    bool TestGuaranteeValidation()
    {
        const auto source = MakeAssociation<int>("example.milliseconds");

        const auto target = MakeAssociation<double>("example.seconds");

        const auto id = ConversionId::Parse("example.duration_conversion").value();

        constexpr EConversionPreservation Preservations[]{
            EConversionPreservation::Undetermined, EConversionPreservation::Lossless,
            EConversionPreservation::Lossy, EConversionPreservation::Conditional};

        constexpr EConversionReversibility Reversibilities[]{
            EConversionReversibility::Undetermined, EConversionReversibility::Reversible,
            EConversionReversibility::Irreversible, EConversionReversibility::Conditional};

        for (const auto preservation : Preservations)
        {
            for (const auto reversibility : Reversibilities)
            {
                const SConversionGuarantees guarantees{preservation, reversibility};

                const auto definition =
                    ConversionDescriptor::Create(id, {1, 0, 0}, source, target, guarantees);

                if (!Check(guarantees.IsValid(), "Known guarantee values are recognized") ||
                    !Check(definition.has_value(), "Declared guarantees are representable"))
                {
                    return false;
                }
            }
        }

        const SConversionGuarantees invalidPreservation{static_cast<EConversionPreservation>(-1),
                                                        EConversionReversibility::Undetermined};

        const SConversionGuarantees invalidReversibility{EConversionPreservation::Undetermined,
                                                         static_cast<EConversionReversibility>(-1)};

        const auto first =
            ConversionDescriptor::Create(id, {1, 0, 0}, source, target, invalidPreservation);

        const auto second =
            ConversionDescriptor::Create(id, {1, 0, 0}, source, target, invalidReversibility);

        const auto expectedError = std::make_error_code(std::errc::invalid_argument);

        return Check(!first && first.error() == expectedError,
                     "Unknown preservation enumerator is rejected") &&
               Check(!second && second.error() == expectedError,
                     "Unknown reversibility enumerator is rejected");
    }

    bool TestEndpointDirection()
    {
        const auto source = MakeAssociation<int>("example.milliseconds");

        const auto target = MakeAssociation<double>("example.seconds");

        const auto independentSource = source;
        const auto independentTarget = target;

        const auto definition =
            ConversionDescriptor::Create(ConversionId::Parse("example.duration_conversion").value(),
                                         {1, 0, 0}, source, target)
                .value();

        return Check(definition.MatchesEndpoints(source, target),
                     "Exact ordered endpoints match") &&
               Check(!definition.MatchesEndpoints(target, source),
                     "Reverse direction is not inferred") &&
               Check(!definition.MatchesEndpoints(independentSource, target),
                     "Independent source is not implicitly equivalent") &&
               Check(!definition.MatchesEndpoints(source, independentTarget),
                     "Independent target is not implicitly equivalent");
    }

    bool TestOpenSemanticRelations()
    {
        const auto source = MakeAssociation<int>("example.milliseconds");

        const auto target = MakeAssociation<int>("example.sample_count", "example.count");

        const auto definition = ConversionDescriptor::Create(
            ConversionId::Parse("example.duration_to_count").value(), {1, 0, 0}, source, target);

        const auto normalization = ConversionDescriptor::Create(
            ConversionId::Parse("example.normalize_duration").value(), {1, 0, 0}, source, source);

        return Check(definition.has_value(), "Cross-semantic definition is representable") &&
               Check(definition->MatchesEndpoints(source, target),
                     "Cross-semantic endpoints remain explicit") &&
               Check(normalization.has_value(), "Same-association conversion is representable") &&
               Check(normalization->MatchesEndpoints(source, source),
                     "Same-association endpoints are retained");
    }

    bool TestMultipleDefinitions()
    {
        const auto source = MakeAssociation<int>("example.milliseconds");

        const auto target = MakeAssociation<int>("example.seconds");

        const auto first =
            ConversionDescriptor::Create(
                ConversionId::Parse("example.exact_duration").value(), {1, 0, 0}, source, target,
                {EConversionPreservation::Conditional, EConversionReversibility::Conditional})
                .value();

        const auto second =
            ConversionDescriptor::Create(
                ConversionId::Parse("example.truncated_duration").value(), {2, 0, 0}, source,
                target, {EConversionPreservation::Lossy, EConversionReversibility::Irreversible})
                .value();

        return Check(first.MatchesEndpoints(source, target),
                     "First definition matches its endpoints") &&
               Check(second.MatchesEndpoints(source, target),
                     "Second definition matches the same endpoints") &&
               Check(first.Id() != second.Id(), "Conversion identities remain distinct") &&
               Check(!VersionsEqual(first.Version(), second.Version()),
                     "Conversion versions evolve independently") &&
               Check(first.Guarantees().Preservation != second.Guarantees().Preservation,
                     "Alternative conversion guarantees remain distinct");
    }

    bool TestOwnershipAndMove()
    {
        const auto source = MakeAssociation<int>("example.milliseconds");

        const auto target = MakeAssociation<double>("example.seconds");

        auto id = ConversionId::Parse("example.duration_conversion").value();

        auto guarantees = SConversionGuarantees{EConversionPreservation::Conditional,
                                                EConversionReversibility::Conditional};

        auto original =
            ConversionDescriptor::Create(id, {1, 0, 0}, source, target, guarantees).value();

        id = ConversionId{};

        guarantees.Preservation = EConversionPreservation::Undetermined;

        const auto copied = original;

        const auto moved = std::move(original);

        return Check(!original.HasValue(), "Moved definition becomes empty") &&
               Check(original.Source() == nullptr && original.Target() == nullptr,
                     "Moved definition exposes no endpoints") &&
               Check(!original.MatchesEndpoints(source, target),
                     "Moved definition cannot match endpoints") &&
               Check(moved.HasValue(), "Moved destination retains its identity") &&
               Check(moved.Id().Text() == "example.duration_conversion",
                     "Definition owns its identity") &&
               Check(copied.Id() == moved.Id(), "Copy preserves conversion identity") &&
               Check(moved.Guarantees().Preservation == EConversionPreservation::Conditional,
                     "Definition owns its guarantee declaration") &&
               Check(copied.MatchesEndpoints(source, target),
                     "Copy preserves borrowed endpoints") &&
               Check(moved.MatchesEndpoints(source, target), "Move preserves borrowed endpoints");
    }

    bool TestInvalidDefinitions()
    {
        auto invalidAssociation = MakeAssociation<int>("example.milliseconds");

        const auto validAssociation = std::move(invalidAssociation);

        const auto id = ConversionId::Parse("example.duration_conversion").value();

        const auto emptyId = ConversionDescriptor::Create(ConversionId{}, {1, 0, 0},
                                                          validAssociation, validAssociation);

        const auto invalidSource =
            ConversionDescriptor::Create(id, {1, 0, 0}, invalidAssociation, validAssociation);

        const auto invalidTarget =
            ConversionDescriptor::Create(id, {1, 0, 0}, validAssociation, invalidAssociation);

        const auto expectedError = std::make_error_code(std::errc::invalid_argument);

        return Check(!emptyId && emptyId.error() == expectedError,
                     "Empty conversion identity is rejected") &&
               Check(!invalidSource && invalidSource.error() == expectedError,
                     "Invalid source association is rejected") &&
               Check(!invalidTarget && invalidTarget.error() == expectedError,
                     "Invalid target association is rejected");
    }
} // namespace

int main()
{
    const bool definitionPassed = TestDefinition();
    const bool defaultsPassed = TestDefaultGuarantees();
    const bool guaranteesPassed = TestGuaranteeValidation();
    const bool directionPassed = TestEndpointDirection();
    const bool semanticPassed = TestOpenSemanticRelations();
    const bool multiplePassed = TestMultipleDefinitions();
    const bool ownershipPassed = TestOwnershipAndMove();
    const bool invalidPassed = TestInvalidDefinitions();

    std::cout << "ConversionId: size=" << sizeof(ConversionId)
              << ", alignment=" << alignof(ConversionId) << " bytes\n";

    std::cout << "SConversionGuarantees: size=" << sizeof(SConversionGuarantees)
              << ", alignment=" << alignof(SConversionGuarantees) << " bytes\n";

    std::cout << "ConversionDescriptor: size=" << sizeof(ConversionDescriptor)
              << ", alignment=" << alignof(ConversionDescriptor) << " bytes\n";

    if (!definitionPassed || !defaultsPassed || !guaranteesPassed || !directionPassed ||
        !semanticPassed || !multiplePassed || !ownershipPassed || !invalidPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All conversion descriptor tests passed.\n";

    return EXIT_SUCCESS;
}
