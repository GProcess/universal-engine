#include <ue/foundation/Error.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValue;
    using ue::information::SemanticValueView;
    using ue::information::Value;
    using ue::information::ValueView;

    class TrackedValue final
    {
    public:
        explicit TrackedValue(int& destructionCount) noexcept : DestructionCount_(&destructionCount)
        {
        }

        TrackedValue(const TrackedValue&) = delete;
        TrackedValue& operator=(const TrackedValue&) = delete;

        TrackedValue(TrackedValue&&) = delete;
        TrackedValue& operator=(TrackedValue&&) = delete;

        ~TrackedValue() noexcept
        {
            ++*DestructionCount_;
        }

    private:
        int* DestructionCount_;
    };

    static_assert(std::is_trivially_copyable_v<SemanticValueView>);

    static_assert(!std::is_copy_constructible_v<SemanticValue>);
    static_assert(!std::is_copy_assignable_v<SemanticValue>);

    static_assert(std::is_nothrow_move_constructible_v<SemanticValue>);
    static_assert(std::is_nothrow_move_assignable_v<SemanticValue>);

    template <typename AssociationType>
    concept CRvalueAssociationBorrowable = requires(AssociationType&& association, ValueView view) {
        SemanticValueView::Bind(std::move(association), view);
    };

    template <typename AssociationType>
    concept CRvalueAssociationBindable = requires(AssociationType&& association, Value&& value) {
        SemanticValue::Bind(std::move(association), std::move(value));
    };

    template <typename OwnerType>
    concept CRvalueReadOnlyProjectable =
        requires(OwnerType&& owner) { std::move(owner).AsReadOnly(); };

    template <typename OwnerType>
    concept CRvalueMutableProjectable =
        requires(OwnerType&& owner) { std::move(owner).AsNativeMutable(); };

    static_assert(!CRvalueAssociationBorrowable<NativeRepresentation>);
    static_assert(!CRvalueAssociationBindable<NativeRepresentation>);

    static_assert(!CRvalueReadOnlyProjectable<SemanticValue>);
    static_assert(!CRvalueMutableProjectable<SemanticValue>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType>
    NativeRepresentation MakeAssociation(std::string_view semantic = "example.number",
                                         std::string_view representation = "example.integer")
    {
        const auto semanticType =
            SemanticTypeDescriptor::Create(SemanticTypeId::Parse(semantic).value(), {1, 0, 0})
                .value();

        return NativeRepresentation::Create<ValueType>(
                   RepresentationDescriptor::Create(RepresentationId::Parse(representation).value(),
                                                    {2, 0, 0}, semanticType)
                       .value())
            .value();
    }

    bool TestEmptyInformation()
    {
        const SemanticValueView view;
        SemanticValue owner;

        return Check(!view.HasValue(), "Empty semantic view") &&
               Check(view.Association() == nullptr, "Empty view has no association") &&
               Check(!view.NativeView().HasValue(), "Empty semantic view has no native view") &&
               Check(!owner.HasValue(), "Empty semantic owner") &&
               Check(owner.Association() == nullptr, "Empty owner has no association") &&
               Check(!owner.AsReadOnly().HasValue(),
                     "Empty owner projects an empty semantic view") &&
               Check(!owner.AsNativeMutable().HasValue(),
                     "Empty owner projects an empty mutable view") &&
               Check(!owner.CanClone(), "Empty owner cannot be cloned");
    }

    bool TestBorrowedInformation()
    {
        const auto association = MakeAssociation<int>();

        int number = 42;

        const auto bound = SemanticValueView::Bind(association, ValueView::Borrow(number));

        if (!Check(bound.has_value(), "Semantic borrowing succeeds"))
        {
            return false;
        }

        const auto copied = *bound;

        number = 84;

        return Check(copied.HasValue(), "Copied view remains valid") &&
               Check(copied.Association() == &association, "Borrowed association is preserved") &&
               Check(copied.NativeView().TryGet<int>() == &number,
                     "Borrowed native address is preserved") &&
               Check(*copied.NativeView().TryGet<int>() == 84,
                     "Borrowed view observes native changes") &&
               Check(copied.Association()->Descriptor().SemanticId().Text() == "example.number",
                     "Semantic identity is available");
    }

    bool TestRejectedBorrowing()
    {
        const auto association = MakeAssociation<int>();

        const double incompatible = 42.0;

        const auto rejected = SemanticValueView::Bind(association, ValueView::Borrow(incompatible));

        const auto empty = SemanticValueView::Bind(association, ValueView{});

        return Check(!rejected, "Incompatible native type is rejected") &&
               Check(rejected.error() == std::make_error_code(std::errc::invalid_argument),
                     "Incompatible binding reports invalid argument") &&
               Check(!empty, "Empty native view is rejected");
    }

    bool TestContextualMeaning()
    {
        const auto duration = MakeAssociation<int>("example.duration", "example.milliseconds");

        const auto temperature = MakeAssociation<int>("example.temperature", "example.celsius");

        const int number = 42;
        const auto view = ValueView::Borrow(number);

        const auto first = SemanticValueView::Bind(duration, view);
        const auto second = SemanticValueView::Bind(temperature, view);

        if (!Check(first && second, "Explicit contextual bindings succeed"))
        {
            return false;
        }

        return Check(first->Association() == &duration, "Duration association is preserved") &&
               Check(second->Association() == &temperature,
                     "Temperature association is preserved") &&
               Check(first->Association()->Descriptor().SemanticId() !=
                         second->Association()->Descriptor().SemanticId(),
                     "Equal native types can have different meanings") &&
               Check(first->NativeView().TryGet<int>() == second->NativeView().TryGet<int>(),
                     "Native objects are not copied");
    }

    bool TestOwnedBinding()
    {
        const auto association = MakeAssociation<int>();

        auto native = Value::Make<int>(42);

        const auto* address = native.AsReadOnly().TryGet<int>();

        auto bound = SemanticValue::Bind(association, std::move(native));

        if (!Check(bound.has_value(), "Semantic ownership binding succeeds"))
        {
            return false;
        }

        if (!Check(!native.HasValue(), "Native ownership is transferred") ||
            !Check(bound->HasValue(), "Semantic owner contains information") ||
            !Check(bound->Association() == &association, "Semantic owner borrows the association"))
        {
            return false;
        }

        const auto view = bound->AsReadOnly();

        auto* mutableNumber = bound->AsNativeMutable().TryGet<int>();

        if (!Check(mutableNumber != nullptr && mutableNumber == address,
                   "Owned native address remains stable"))
        {
            return false;
        }

        *mutableNumber = 84;

        return Check(view.Association() == &association,
                     "Read-only projection preserves association") &&
               Check(view.NativeView().TryGet<int>() == address,
                     "Read-only projection preserves address") &&
               Check(*view.NativeView().TryGet<int>() == 84,
                     "Read-only projection observes native mutation");
    }

    bool TestRejectedOwnershipTransfer()
    {
        const auto association = MakeAssociation<int>();

        auto native = Value::Make<double>(42.0);

        const auto* address = native.AsReadOnly().TryGet<double>();

        const auto rejected = SemanticValue::Bind(association, std::move(native));

        if (!Check(!rejected, "Incompatible owned binding is rejected") ||
            !Check(rejected.error() == std::make_error_code(std::errc::invalid_argument),
                   "Rejected binding reports invalid argument") ||
            !Check(native.HasValue(), "Rejected binding preserves original ownership") ||
            !Check(native.AsReadOnly().TryGet<double>() == address,
                   "Rejected binding preserves original address"))
        {
            return false;
        }

        Value empty;

        const auto rejectedEmpty = SemanticValue::Bind(association, std::move(empty));

        return Check(!rejectedEmpty, "Empty owned information is rejected");
    }

    bool TestInvalidAssociation()
    {
        auto association = MakeAssociation<int>();

        const auto transferred = std::move(association);

        if (!Check(transferred.HasValue() && !association.HasValue(),
                   "Moved association becomes empty"))
        {
            return false;
        }

        const int number = 42;

        const auto borrowed = SemanticValueView::Bind(association, ValueView::Borrow(number));

        auto native = Value::Make<int>(42);

        const auto owned = SemanticValue::Bind(association, std::move(native));

        return Check(!borrowed, "Invalid borrowed association is rejected") &&
               Check(!owned, "Invalid owned association is rejected") &&
               Check(native.HasValue(), "Invalid association does not consume ownership");
    }

    bool TestOwnershipLifetime()
    {
        const auto association = MakeAssociation<int>();

        auto source = SemanticValue::Bind(association, Value::Make<int>(42)).value();

        const auto view = source.AsReadOnly();

        const auto* address = view.NativeView().TryGet<int>();

        auto destination = std::move(source);

        if (!Check(!source.HasValue(), "Move construction empties source") ||
            !Check(source.Association() == nullptr, "Moved source has no association") ||
            !Check(destination.HasValue(), "Destination owns information") ||
            !Check(destination.AsReadOnly().NativeView().TryGet<int>() == address,
                   "Move construction preserves native address"))
        {
            return false;
        }

        source = std::move(destination);

        if (!Check(!destination.HasValue(), "Move assignment empties source") ||
            !Check(source.Association() == &association, "Move assignment preserves association") ||
            !Check(source.AsReadOnly().NativeView().TryGet<int>() == address,
                   "Move assignment preserves native address") ||
            !Check(view.NativeView().TryGet<int>() == address && *address == 42,
                   "Existing semantic view survives ownership transfer"))
        {
            return false;
        }

        source.Reset();
        source.Reset();

        return Check(!source.HasValue(), "Reset empties semantic owner") &&
               Check(source.Association() == nullptr, "Reset clears association") &&
               Check(!source.AsReadOnly().HasValue(), "Reset owner projects an empty view");
    }

    bool TestOwnershipReplacement()
    {
        int destructionCount = 0;

        const auto trackedAssociation =
            MakeAssociation<TrackedValue>("example.resource", "example.tracked_resource");

        const auto integerAssociation = MakeAssociation<int>();

        auto destination =
            SemanticValue::Bind(trackedAssociation, Value::Make<TrackedValue>(destructionCount))
                .value();

        auto source = SemanticValue::Bind(integerAssociation, Value::MakeCopyable<int>(42)).value();

        const auto sourceView = source.AsReadOnly();

        const auto* address = sourceView.NativeView().TryGet<int>();

        if (!Check(destination.HasValue(), "Destination initially owns a tracked object") ||
            !Check(!destination.CanClone(), "Non-copyable ownership policy is preserved") ||
            !Check(address != nullptr && *address == 42, "Source initially owns a valid integer") ||
            !Check(destructionCount == 0, "Tracked object remains alive before replacement"))
        {
            return false;
        }

        destination = std::move(source);

        if (!Check(destructionCount == 1,
                   "Replacement destroys the previous object exactly once") ||
            !Check(!source.HasValue(), "Replacement empties the source") ||
            !Check(source.Association() == nullptr, "Replacement clears the source association") ||
            !Check(destination.Association() == &integerAssociation,
                   "Replacement transfers the correct association") ||
            !Check(destination.CanClone(), "Replacement transfers the correct clone policy") ||
            !Check(destination.AsReadOnly().NativeView().TryGet<int>() == address,
                   "Replacement preserves the incoming native address") ||
            !Check(sourceView.NativeView().TryGet<int>() == address && *address == 42,
                   "Existing incoming view remains valid"))
        {
            return false;
        }

        destination.Reset();

        return Check(!destination.HasValue(), "Replacement destination can be reset") &&
               Check(destructionCount == 1, "Replaced object is not destroyed again");
    }

    bool TestClonePolicy()
    {
        const auto association = MakeAssociation<int>();

        const SemanticValue empty;

        const auto invalid = empty.Clone();

        const auto owner = SemanticValue::Bind(association, Value::Make<int>(42)).value();

        const auto unsupported = owner.Clone();

        return Check(!invalid, "Empty semantic clone is rejected") &&
               Check(invalid.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Empty clone preserves native error semantics") &&
               Check(!owner.CanClone(), "Native clone policy is preserved") &&
               Check(!unsupported, "Disabled cloning is rejected") &&
               Check(unsupported.error() ==
                         std::make_error_code(std::errc::operation_not_supported),
                     "Disabled clone preserves native error semantics");
    }

    bool TestSemanticClone()
    {
        const auto association = MakeAssociation<int>();

        const auto original =
            SemanticValue::Bind(association, Value::MakeCopyable<int>(42)).value();

        auto cloned = original.Clone();

        if (!Check(original.CanClone(), "Semantic cloning is available") ||
            !Check(cloned.has_value(), "Semantic cloning succeeds"))
        {
            return false;
        }

        const auto* originalNumber = original.AsReadOnly().NativeView().TryGet<int>();

        auto* clonedNumber = cloned->AsNativeMutable().TryGet<int>();

        if (!Check(originalNumber != nullptr && clonedNumber != nullptr,
                   "Both native objects are accessible") ||
            !Check(originalNumber != clonedNumber, "Clone owns a distinct native object") ||
            !Check(cloned->Association() == original.Association(),
                   "Clone reuses the same association") ||
            !Check(cloned->CanClone(), "Clone preserves operation policy"))
        {
            return false;
        }

        *clonedNumber = 84;

        return Check(*originalNumber == 42 && *clonedNumber == 84,
                     "Cloned integer is independently mutable");
    }
} // namespace

int main()
{
    const bool emptyPassed = TestEmptyInformation();
    const bool borrowedPassed = TestBorrowedInformation();
    const bool rejectedBorrowingPassed = TestRejectedBorrowing();
    const bool contextualPassed = TestContextualMeaning();
    const bool ownedPassed = TestOwnedBinding();
    const bool rejectedTransferPassed = TestRejectedOwnershipTransfer();
    const bool invalidAssociationPassed = TestInvalidAssociation();
    const bool lifetimePassed = TestOwnershipLifetime();
    const bool replacementPassed = TestOwnershipReplacement();
    const bool clonePolicyPassed = TestClonePolicy();
    const bool clonePassed = TestSemanticClone();

    std::cout << "SemanticValueView: size=" << sizeof(SemanticValueView)
              << ", alignment=" << alignof(SemanticValueView) << " bytes\n";

    std::cout << "SemanticValue: size=" << sizeof(SemanticValue)
              << ", alignment=" << alignof(SemanticValue) << " bytes\n";

    if (!emptyPassed || !borrowedPassed || !rejectedBorrowingPassed || !contextualPassed ||
        !ownedPassed || !rejectedTransferPassed || !invalidAssociationPassed || !lifetimePassed ||
        !replacementPassed || !clonePolicyPassed || !clonePassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All semantic value tests passed.\n";

    return EXIT_SUCCESS;
}
