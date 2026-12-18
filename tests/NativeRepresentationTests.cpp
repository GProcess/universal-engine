#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace
{
    using ue::information::MutableValueView;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::Value;
    using ue::information::ValueView;

    struct SCustomPoint
    {
        double X = 0.0;
        double Y = 0.0;
    };

    static_assert(!std::is_default_constructible_v<NativeRepresentation>);
    static_assert(std::is_copy_constructible_v<NativeRepresentation>);
    static_assert(std::is_nothrow_move_constructible_v<NativeRepresentation>);
    static_assert(!std::is_copy_assignable_v<NativeRepresentation>);
    static_assert(!std::is_move_assignable_v<NativeRepresentation>);

    template <typename ValueType>
    concept CNativeAssociable = requires(RepresentationDescriptor descriptor) {
        NativeRepresentation::Create<ValueType>(std::move(descriptor));
    };

    template <typename AssociationType>
    concept CRvalueDescriptorAccessible =
        requires(AssociationType&& association) { std::move(association).Descriptor(); };

    static_assert(CNativeAssociable<int>);
    static_assert(CNativeAssociable<SCustomPoint>);
    static_assert(CNativeAssociable<int[3]>);

    static_assert(!CNativeAssociable<void>);
    static_assert(!CNativeAssociable<int&>);
    static_assert(!CNativeAssociable<const int>);
    static_assert(!CNativeAssociable<volatile int>);

    static_assert(!CRvalueDescriptorAccessible<NativeRepresentation>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    RepresentationDescriptor MakeDescriptor(std::string_view semantic,
                                            std::string_view representation)
    {
        const auto semanticType =
            SemanticTypeDescriptor::Create(SemanticTypeId::Parse(semantic).value(), {1, 0, 0})
                .value();

        return RepresentationDescriptor::Create(RepresentationId::Parse(representation).value(),
                                                {2, 0, 0}, semanticType)
            .value();
    }

    bool TestNativeMatch()
    {
        const auto descriptor = MakeDescriptor("example.duration", "example.milliseconds");

        const auto association = NativeRepresentation::Create<int>(descriptor);

        if (!Check(association.has_value(), "Native association can be created"))
        {
            return false;
        }

        const int number = 42;
        const double incompatible = 42.0;

        return Check(association->HasValue(), "Native association is valid") &&
               Check(association->NativeType() != nullptr &&
                         *association->NativeType() == typeid(int),
                     "Association preserves native identity") &&
               Check(association->Descriptor().Id() == descriptor.Id(),
                     "Association preserves representation identity") &&
               Check(association->Matches(ValueView::Borrow(number)),
                     "Matching native type is accepted") &&
               Check(!association->Matches(ValueView::Borrow(incompatible)),
                     "Incompatible native type is rejected") &&
               Check(!association->Matches(ValueView{}), "Empty native view is rejected");
    }

    bool TestCustomNativeType()
    {
        const auto descriptor =
            MakeDescriptor("example.geometry.point", "example.geometry.cartesian_point");

        const auto association = NativeRepresentation::Create<SCustomPoint>(descriptor);

        if (!Check(association.has_value(), "Custom native association can be created"))
        {
            return false;
        }

        const SCustomPoint point{3.0, 4.0};

        const auto view = ValueView::Borrow(point);

        const double unrelated = 3.0;

        return Check(association->Matches(view), "Unknown custom native type is accepted") &&
               Check(!association->Matches(ValueView::Borrow(unrelated)),
                     "Unrelated native type is rejected") &&
               Check(association->Descriptor().SemanticId().Text() == "example.geometry.point",
                     "Custom semantic identity is preserved");
    }

    bool TestOwnedAndMutableInformation()
    {
        const auto descriptor = MakeDescriptor("example.number", "example.integer");

        const auto association = NativeRepresentation::Create<int>(descriptor);

        if (!Check(association.has_value(), "Native association can be created"))
        {
            return false;
        }

        auto owned = Value::Make<int>(42);

        int number = 84;

        const auto mutableView = MutableValueView::Borrow(number);

        if (!Check(association->Matches(owned.AsReadOnly()), "Owned dynamic information matches") ||
            !Check(association->Matches(mutableView.AsReadOnly()),
                   "Mutable dynamic information matches"))
        {
            return false;
        }

        owned.Reset();

        return Check(!association->Matches(owned.AsReadOnly()), "Reset owner no longer matches");
    }

    bool TestNativeArray()
    {
        const auto descriptor = MakeDescriptor("example.vector", "example.integer_triplet");

        const auto association = NativeRepresentation::Create<int[3]>(descriptor);

        if (!Check(association.has_value(), "Native array association can be created"))
        {
            return false;
        }

        int values[]{1, 2, 3};
        int incompatible[]{1, 2};
        int* pointer = values;

        return Check(association->Matches(ValueView::Borrow(values)),
                     "Native array type and extent match") &&
               Check(!association->Matches(ValueView::Borrow(incompatible)),
                     "Different array extent is rejected") &&
               Check(!association->Matches(ValueView::Borrow(pointer)),
                     "Native pointer is not treated as an array");
    }

    bool TestContextualAssociations()
    {
        const auto duration = MakeDescriptor("example.duration", "example.milliseconds");

        const auto temperature = MakeDescriptor("example.temperature", "example.celsius");

        const auto first = NativeRepresentation::Create<int>(duration);

        const auto second = NativeRepresentation::Create<int>(temperature);

        const auto third = NativeRepresentation::Create<double>(duration);

        if (!Check(first && second && third, "Multiple explicit associations can coexist"))
        {
            return false;
        }

        const int integer = 42;
        const double floating = 42.0;

        const auto integerView = ValueView::Borrow(integer);
        const auto floatingView = ValueView::Borrow(floating);

        return Check(first->Matches(integerView) && second->Matches(integerView),
                     "One native type can serve different representations") &&
               Check(first->Descriptor().SemanticId() != second->Descriptor().SemanticId(),
                     "Native equality does not imply semantic equality") &&
               Check(first->Descriptor().Id() == third->Descriptor().Id(),
                     "Representation identity can have multiple native associations") &&
               Check(third->Matches(floatingView) && !third->Matches(integerView),
                     "Each native association checks its own type");
    }

    bool TestAssociationLifetime()
    {
        auto descriptor = MakeDescriptor("example.number", "example.integer");

        const auto association = NativeRepresentation::Create<int>(descriptor);

        if (!Check(association.has_value(), "Association can be created"))
        {
            return false;
        }

        {
            const auto transferred = std::move(descriptor);

            if (!Check(transferred.HasValue() && !descriptor.HasValue(),
                       "Original descriptor can be transferred"))
            {
                return false;
            }
        }

        auto copied = *association;

        const auto transferred = std::move(copied);

        const int number = 42;
        const auto view = ValueView::Borrow(number);

        return Check(!copied.HasValue(), "Moved association becomes empty") &&
               Check(copied.NativeType() == nullptr,
                     "Moved association exposes no native identity") &&
               Check(!copied.Matches(view), "Moved association rejects native matching") &&
               Check(transferred.HasValue() && transferred.Matches(view),
                     "Transferred association remains valid") &&
               Check(transferred.Descriptor().Id().Text() == "example.integer",
                     "Association owns its descriptor") &&
               Check(transferred.Descriptor().Version().Major == 2 &&
                         transferred.Descriptor().SemanticVersion().Major == 1,
                     "Association preserves independent versions");
    }

    bool TestInvalidAssociation()
    {
        auto descriptor = MakeDescriptor("example.number", "example.integer");

        const auto transferred = std::move(descriptor);

        if (!Check(transferred.HasValue() && !descriptor.HasValue(),
                   "Moved-from descriptor is invalid for association"))
        {
            return false;
        }

        const auto result = NativeRepresentation::Create<int>(descriptor);

        return Check(!result, "Invalid representation descriptor is rejected") &&
               Check(result.error() == std::make_error_code(std::errc::invalid_argument),
                     "Invalid native association reports invalid argument");
    }
} // namespace

int main()
{
    const bool nativePassed = TestNativeMatch();
    const bool customPassed = TestCustomNativeType();
    const bool informationPassed = TestOwnedAndMutableInformation();
    const bool arrayPassed = TestNativeArray();
    const bool contextualPassed = TestContextualAssociations();
    const bool lifetimePassed = TestAssociationLifetime();
    const bool invalidPassed = TestInvalidAssociation();

    std::cout << "NativeRepresentation: size=" << sizeof(NativeRepresentation)
              << ", alignment=" << alignof(NativeRepresentation) << " bytes\n";

    if (!nativePassed || !customPassed || !informationPassed || !arrayPassed || !contextualPassed ||
        !lifetimePassed || !invalidPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All native representation tests passed.\n";

    return EXIT_SUCCESS;
}
