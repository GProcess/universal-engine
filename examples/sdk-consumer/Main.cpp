#include <ue/Version.hpp>
#include <ue/authority/FileReadAccess.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/ConversionChain.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <string_view>
#include <system_error>

namespace
{
    struct SPositiveDuration
    {
        std::int64_t Milliseconds = 0;
    };

    ue::TResult<void> ValidatePositiveDuration(const SPositiveDuration& value)
    {
        if (value.Milliseconds < 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    ue::TResult<ue::information::Value> ConvertExactDuration(const std::int64_t& milliseconds)
    {
        if (milliseconds < -1'000'000'000 || milliseconds > 1'000'000'000 ||
            milliseconds % 1000 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        const std::int64_t wholeSeconds = milliseconds / 1000;

        return ue::information::Value::MakeCopyable<double>(static_cast<double>(wholeSeconds));
    }

    ue::TResult<ue::information::SConversionGuarantees>
    AssessDuration(const std::int64_t& milliseconds)
    {
        using ue::information::EConversionPreservation;
        using ue::information::EConversionReversibility;
        using ue::information::SConversionGuarantees;

        if (milliseconds < -1'000'000'000 || milliseconds > 1'000'000'000)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        if (milliseconds % 1000 == 0)
        {
            return SConversionGuarantees{EConversionPreservation::Lossless,
                                         EConversionReversibility::Reversible};
        }

        return SConversionGuarantees{EConversionPreservation::Lossy,
                                     EConversionReversibility::Irreversible};
    }

    ue::TResult<ue::information::Value> ConvertTruncatedDuration(const std::int64_t& milliseconds)
    {
        if (milliseconds < -1'000'000'000 || milliseconds > 1'000'000'000)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        const std::int64_t wholeSeconds = milliseconds / 1000;

        return ue::information::Value::MakeCopyable<double>(static_cast<double>(wholeSeconds));
    }

    ue::TResult<ue::information::Value> ConvertExactSeconds(const double& seconds)
    {
        if (!(seconds >= -1'000'000.0 && seconds <= 1'000'000.0))
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        const auto wholeSeconds = static_cast<std::int64_t>(seconds);

        if (static_cast<double>(wholeSeconds) != seconds)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return ue::information::Value::MakeCopyable<std::int64_t>(wholeSeconds * 1000);
    }
} // namespace

int main()
{
    const auto semanticType = ue::information::SemanticTypeId::Parse("ue.core.duration");

    const auto representation =
        ue::information::RepresentationId::Parse("ue.core.duration.milliseconds");

    if (!semanticType || !representation || semanticType->Text() != "ue.core.duration" ||
        representation->Text() != "ue.core.duration.milliseconds")
    {
        return EXIT_FAILURE;
    }

    const auto semanticDescriptor =
        ue::information::SemanticTypeDescriptor::Create(*semanticType, {1, 0, 0});

    if (!semanticDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto representationDescriptor = ue::information::RepresentationDescriptor::Create(
        *representation, {2, 0, 0}, *semanticDescriptor);

    if (!representationDescriptor || representationDescriptor->Id() != *representation ||
        representationDescriptor->SemanticId() != *semanticType ||
        representationDescriptor->Version().Major != 2 ||
        representationDescriptor->SemanticVersion().Major != 1)
    {
        return EXIT_FAILURE;
    }

    const auto nativeRepresentation =
        ue::information::NativeRepresentation::Create<std::int64_t>(*representationDescriptor);

    if (!nativeRepresentation)
    {
        return EXIT_FAILURE;
    }

    const auto directComparison =
        ue::information::CompareRepresentations(*nativeRepresentation, *nativeRepresentation);

    if (!directComparison || !directComparison->HasMatchingMetadata() ||
        directComparison->DirectCompatibility != ue::information::ECompatibility::Compatible)
    {
        return EXIT_FAILURE;
    }

    const auto independentRepresentation = *nativeRepresentation;

    const auto independentComparison =
        ue::information::CompareRepresentations(*nativeRepresentation, independentRepresentation);

    if (!independentComparison || independentComparison->SameAssociation ||
        !independentComparison->HasMatchingMetadata() ||
        independentComparison->NativeCompatibility != ue::information::ECompatibility::Compatible ||
        independentComparison->DirectCompatibility != ue::information::ECompatibility::Undetermined)
    {
        return EXIT_FAILURE;
    }

    const auto secondsId = ue::information::RepresentationId::Parse("ue.core.duration.seconds");

    const auto durationConversionId =
        ue::information::ConversionId::Parse("example.milliseconds_to_seconds");

    if (!secondsId || !durationConversionId)
    {
        return EXIT_FAILURE;
    }

    const auto secondsDescriptor = ue::information::RepresentationDescriptor::Create(
        *secondsId, {1, 0, 0}, *semanticDescriptor);

    if (!secondsDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto secondsAssociation =
        ue::information::NativeRepresentation::Create<double>(*secondsDescriptor);

    if (!secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto durationConversion = ue::information::ConversionDescriptor::Create(
        *durationConversionId, {1, 0, 0}, *nativeRepresentation, *secondsAssociation,
        {ue::information::EConversionPreservation::Conditional,
         ue::information::EConversionReversibility::Conditional});

    if (!durationConversion ||
        !durationConversion->MatchesEndpoints(*nativeRepresentation, *secondsAssociation) ||
        durationConversion->MatchesEndpoints(*secondsAssociation, *nativeRepresentation) ||
        durationConversion->Guarantees().Preservation !=
            ue::information::EConversionPreservation::Conditional)
    {
        return EXIT_FAILURE;
    }

    const std::int64_t milliseconds = 5000;
    const double seconds = 5.0;

    if (!nativeRepresentation->Matches(ue::information::ValueView::Borrow(milliseconds)) ||
        nativeRepresentation->Matches(ue::information::ValueView::Borrow(seconds)))
    {
        return EXIT_FAILURE;
    }

    const auto semanticView = ue::information::SemanticValueView::Bind(
        *nativeRepresentation, ue::information::ValueView::Borrow(milliseconds));

    if (!semanticView || semanticView->Association() != &*nativeRepresentation ||
        semanticView->NativeView().TryGet<std::int64_t>() != &milliseconds)
    {
        return EXIT_FAILURE;
    }

    const auto exactConversionId =
        ue::information::ConversionId::Parse("example.exact_milliseconds_to_seconds");

    if (!exactConversionId)
    {
        return EXIT_FAILURE;
    }

    const auto exactConversionDescriptor = ue::information::ConversionDescriptor::Create(
        *exactConversionId, {1, 0, 0}, *nativeRepresentation, *secondsAssociation,
        {ue::information::EConversionPreservation::Lossless,
         ue::information::EConversionReversibility::Reversible});

    if (!exactConversionDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto exactConverter =
        ue::information::NativeConversion::Create<std::int64_t, double, ConvertExactDuration>(
            *exactConversionDescriptor);

    if (!exactConverter)
    {
        return EXIT_FAILURE;
    }

    const auto convertedDuration = exactConverter->Convert(*semanticView);

    if (!convertedDuration || convertedDuration->Association() != &*secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto* convertedSeconds = convertedDuration->AsReadOnly().NativeView().TryGet<double>();

    if (convertedSeconds == nullptr || *convertedSeconds != seconds)
    {
        return EXIT_FAILURE;
    }

    const std::int64_t fractionalDuration = 1750;

    const auto fractionalView = ue::information::SemanticValueView::Bind(
        *nativeRepresentation, ue::information::ValueView::Borrow(fractionalDuration));

    if (!fractionalView)
    {
        return EXIT_FAILURE;
    }

    const auto rejectedDuration = exactConverter->Convert(*fractionalView);

    if (rejectedDuration ||
        rejectedDuration.error() != std::make_error_code(std::errc::result_out_of_range))
    {
        return EXIT_FAILURE;
    }

    const auto conditionalConverter = ue::information::NativeConversion::CreateAssessed<
        std::int64_t, double, ConvertTruncatedDuration, AssessDuration>(*durationConversion);

    if (!conditionalConverter || !conditionalConverter->CanAssess())
    {
        return EXIT_FAILURE;
    }

    const auto conditionalExact = conditionalConverter->Convert(*semanticView);

    if (!conditionalExact || conditionalExact->Association() != &*secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto* exactSeconds = conditionalExact->AsReadOnly().NativeView().TryGet<double>();

    if (exactSeconds == nullptr || *exactSeconds != 5.0)
    {
        return EXIT_FAILURE;
    }

    const auto conditionalRejected = conditionalConverter->Convert(*fractionalView);

    if (conditionalRejected ||
        conditionalRejected.error() != std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto acceptedLoss = conditionalConverter->Convert(
        *fractionalView, ue::information::SConversionPolicy{.AllowLossy = true});

    if (!acceptedLoss || acceptedLoss->Association() != &*secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto* truncatedSeconds = acceptedLoss->AsReadOnly().NativeView().TryGet<double>();

    if (truncatedSeconds == nullptr || *truncatedSeconds != 1.0)
    {
        return EXIT_FAILURE;
    }

    const auto rejectedReversibility = conditionalConverter->Convert(
        *fractionalView,
        ue::information::SConversionPolicy{.AllowLossy = true, .RequireReversible = true});

    if (rejectedReversibility ||
        rejectedReversibility.error() != std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto reverseConversionId =
        ue::information::ConversionId::Parse("example.exact_seconds_to_milliseconds");

    if (!reverseConversionId)
    {
        return EXIT_FAILURE;
    }

    const auto reverseDescriptor = ue::information::ConversionDescriptor::Create(
        *reverseConversionId, {1, 0, 0}, *secondsAssociation, *nativeRepresentation,
        {ue::information::EConversionPreservation::Lossless,
         ue::information::EConversionReversibility::Reversible});

    if (!reverseDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto reverseConverter =
        ue::information::NativeConversion::Create<double, std::int64_t, ConvertExactSeconds>(
            *reverseDescriptor);

    if (!reverseConverter)
    {
        return EXIT_FAILURE;
    }

    const std::array roundTripPath{std::cref(*exactConverter), std::cref(*reverseConverter)};

    constexpr ue::information::SConversionPolicy RoundTripPolicy{.RequireReversible = true};

    const auto pathAssessment = ue::information::AssessConversionPath(
        *nativeRepresentation, *nativeRepresentation, roundTripPath, RoundTripPolicy);

    if (!pathAssessment || *pathAssessment != ue::information::ECompatibility::Adaptable)
    {
        return EXIT_FAILURE;
    }

    const auto roundTrip = ue::information::ConvertChain(*semanticView, *nativeRepresentation,
                                                         roundTripPath, RoundTripPolicy);

    if (!roundTrip || roundTrip->Association() != &*nativeRepresentation)
    {
        return EXIT_FAILURE;
    }

    const auto* roundTripMilliseconds = roundTrip->AsReadOnly().NativeView().TryGet<std::int64_t>();

    if (roundTripMilliseconds == nullptr || *roundTripMilliseconds != milliseconds ||
        roundTripMilliseconds == &milliseconds)
    {
        return EXIT_FAILURE;
    }

    const auto semanticOwner = ue::information::SemanticValue::Bind(
        *nativeRepresentation, ue::information::Value::MakeCopyable<std::int64_t>(5000));

    if (!semanticOwner || !semanticOwner->CanClone())
    {
        return EXIT_FAILURE;
    }

    const auto semanticClone = semanticOwner->Clone();

    if (!semanticClone || semanticClone->Association() != semanticOwner->Association())
    {
        return EXIT_FAILURE;
    }

    const auto* semanticNumber = semanticOwner->AsReadOnly().NativeView().TryGet<std::int64_t>();

    const auto* clonedSemanticNumber =
        semanticClone->AsReadOnly().NativeView().TryGet<std::int64_t>();

    if (semanticNumber == nullptr || clonedSemanticNumber == nullptr ||
        semanticNumber == clonedSemanticNumber || *semanticNumber != 5000 ||
        *clonedSemanticNumber != 5000)
    {
        return EXIT_FAILURE;
    }

    const auto customSemanticId =
        ue::information::SemanticTypeId::Parse("example.nonnegative_duration");

    const auto customRepresentationId =
        ue::information::RepresentationId::Parse("example.nonnegative_milliseconds");

    if (!customSemanticId || !customRepresentationId)
    {
        return EXIT_FAILURE;
    }

    const auto customType =
        ue::information::SemanticTypeDescriptor::Create(*customSemanticId, {1, 0, 0});

    if (!customType)
    {
        return EXIT_FAILURE;
    }

    const auto customDescriptor = ue::information::RepresentationDescriptor::Create(
        *customRepresentationId, {1, 0, 0}, *customType);

    if (!customDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto customAssociation = ue::information::NativeRepresentation::CreateValidated<
        SPositiveDuration, ValidatePositiveDuration>(*customDescriptor);

    if (!customAssociation || !customAssociation->CanValidate())
    {
        return EXIT_FAILURE;
    }

    SPositiveDuration customDuration{5000};

    const auto customValue = ue::information::SemanticValueView::Bind(
        *customAssociation, ue::information::ValueView::Borrow(customDuration));

    if (!customValue || !customValue->Validate())
    {
        return EXIT_FAILURE;
    }

    customDuration.Milliseconds = -1;

    const auto invalidDuration = customValue->Validate();

    if (invalidDuration ||
        invalidDuration.error() != std::make_error_code(std::errc::result_out_of_range))
    {
        return EXIT_FAILURE;
    }

    int number = 42;

    const auto mutableView = ue::information::MutableValueView::Borrow(number);
    const auto view = mutableView.AsReadOnly();

    if (mutableView.TryGet<int>() != &number || view.TryGet<int>() != &number ||
        view.TryGet<double>() != nullptr)
    {
        return EXIT_FAILURE;
    }

    *mutableView.TryGet<int>() = 84;

    if (number != 84 || *view.TryGet<int>() != 84)
    {
        return EXIT_FAILURE;
    }

    auto owned = ue::information::Value::MakeCopyable<int>(42);

    const auto ownedView = owned.AsReadOnly();
    const auto* ownedNumber = ownedView.TryGet<int>();

    if (!owned.HasValue() || !owned.CanClone() || ownedNumber == nullptr || *ownedNumber != 42 ||
        ownedView.TryGet<double>() != nullptr)
    {
        return EXIT_FAILURE;
    }

    auto cloned = owned.Clone();

    if (!cloned)
    {
        return EXIT_FAILURE;
    }

    auto* clonedNumber = cloned->AsMutable().TryGet<int>();

    if (clonedNumber == nullptr || clonedNumber == ownedNumber || *clonedNumber != 42)
    {
        return EXIT_FAILURE;
    }

    *clonedNumber = 84;

    if (*ownedNumber != 42 || *clonedNumber != 84)
    {
        return EXIT_FAILURE;
    }

    const std::error_code error = ue::EErrorCode::InvalidState;

    if (!error || error.category().name() != std::string_view{"universal_engine"})
    {
        return EXIT_FAILURE;
    }

    std::array<char, 32> buffer{};

    ue::authority::FileReadAccess denied;

    const auto rejected = denied.Read(buffer);

    if (rejected || rejected.error() != std::make_error_code(std::errc::permission_denied))
    {
        return EXIT_FAILURE;
    }

    auto access = ue::authority::GrantFileRead("ue-sdk-fixture.txt");

    if (!access || !access->IsValid())
    {
        return EXIT_FAILURE;
    }

    const ue::TResult<std::size_t> read = access->Read(buffer);

    if (!read || std::string_view{buffer.data(), *read} != "Universal Engine")
    {
        return EXIT_FAILURE;
    }

    const auto end = access->Read(buffer);

    if (!end || *end != 0)
    {
        return EXIT_FAILURE;
    }

    const auto closed = access->Close();

    if (!closed || access->IsValid())
    {
        return EXIT_FAILURE;
    }

    const auto version = ue::GetVersion();

    std::cout << "Universal Engine " << version.Major << '.' << version.Minor << '.'
              << version.Patch << '\n';

    std::cout.flush();

    return std::cout ? EXIT_SUCCESS : EXIT_FAILURE;
}
