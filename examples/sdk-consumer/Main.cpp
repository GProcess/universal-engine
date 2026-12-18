#include <ue/Version.hpp>
#include <ue/authority/FileReadAccess.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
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
