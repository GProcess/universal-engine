#include <ue/foundation/Error.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using ue::information::CNativeObject;
    using ue::information::MutableValueView;
    using ue::information::Value;
    using ue::information::ValueView;

    struct SCustomValue
    {
        int Number = 0;
        std::string Text;
    };

    class IncompleteType;

    class ImmovableValue final
    {
    public:
        explicit ImmovableValue(int& destructionCount) noexcept
            : DestructionCount_(&destructionCount)
        {
        }

        ImmovableValue(const ImmovableValue&) = delete;
        ImmovableValue& operator=(const ImmovableValue&) = delete;

        ImmovableValue(ImmovableValue&&) = delete;
        ImmovableValue& operator=(ImmovableValue&&) = delete;

        ~ImmovableValue()
        {
            ++*DestructionCount_;
        }

    private:
        int* DestructionCount_;
    };

    struct alignas(64) SAlignedValue
    {
        std::array<std::byte, 64> Bytes{};
    };

    struct SThrowingConstruction
    {
        ImmovableValue Member;

        explicit SThrowingConstruction(int& destructionCount) : Member(destructionCount)
        {
            throw std::runtime_error("Construction failed");
        }
    };

    struct SThrowingCopy
    {
        int Number = 42;

        SThrowingCopy() = default;

        SThrowingCopy(const SThrowingCopy& other) : Number(other.Number)
        {
            throw std::runtime_error("Copy failed");
        }
    };

    template <typename ValueType>
    concept CBorrowable =
        requires(ValueType&& value) { ValueView::Borrow(std::forward<ValueType>(value)); };

    static_assert(CNativeObject<int>);
    static_assert(CNativeObject<int[3]>);
    static_assert(CNativeObject<SCustomValue>);
    static_assert(CNativeObject<std::unique_ptr<int>>);

    static_assert(!CNativeObject<void>);
    static_assert(!CNativeObject<int&>);
    static_assert(!CNativeObject<const int>);
    static_assert(!CNativeObject<volatile int>);
    static_assert(!CNativeObject<IncompleteType>);

    static_assert(CBorrowable<int&>);
    static_assert(CBorrowable<const int&>);

    static_assert(!CBorrowable<int>);
    static_assert(!CBorrowable<const int>);
    static_assert(!CBorrowable<volatile int&>);

    static_assert(std::is_trivially_copyable_v<ValueView>);

    static_assert(std::same_as<decltype(std::declval<ValueView>().TryGet<int>()), const int*>);

    template <typename ValueType>
    concept CMutableBorrowable =
        requires(ValueType&& value) { MutableValueView::Borrow(std::forward<ValueType>(value)); };

    static_assert(CMutableBorrowable<int&>);
    static_assert(CMutableBorrowable<int (&)[3]>);

    static_assert(!CMutableBorrowable<const int&>);
    static_assert(!CMutableBorrowable<volatile int&>);
    static_assert(!CMutableBorrowable<int>);
    static_assert(!CMutableBorrowable<const int>);

    static_assert(std::is_trivially_copyable_v<MutableValueView>);

    static_assert(
        std::same_as<decltype(std::declval<const MutableValueView&>().TryGet<int>()), int*>);

    static_assert(std::same_as<decltype(std::declval<MutableValueView>().AsReadOnly()), ValueView>);

    static_assert(!std::is_constructible_v<MutableValueView, ValueView>);

    template <typename OwnerType>
    concept CReadOnlyProjectable =
        requires(OwnerType&& owner) { std::forward<OwnerType>(owner).AsReadOnly(); };

    template <typename OwnerType>
    concept CMutableProjectable =
        requires(OwnerType&& owner) { std::forward<OwnerType>(owner).AsMutable(); };

    static_assert(!std::is_copy_constructible_v<Value>);
    static_assert(!std::is_copy_assignable_v<Value>);

    static_assert(std::is_nothrow_move_constructible_v<Value>);
    static_assert(std::is_nothrow_move_assignable_v<Value>);
    static_assert(std::is_nothrow_destructible_v<Value>);

    static_assert(CReadOnlyProjectable<Value&>);
    static_assert(CReadOnlyProjectable<const Value&>);
    static_assert(!CReadOnlyProjectable<Value>);
    static_assert(!CReadOnlyProjectable<const Value>);

    static_assert(CMutableProjectable<Value&>);
    static_assert(!CMutableProjectable<const Value&>);
    static_assert(!CMutableProjectable<Value>);

    template <typename ValueType>
    concept CDefaultCopyableOwnership = requires { Value::MakeCopyable<ValueType>(); };

    static_assert(CDefaultCopyableOwnership<int>);
    static_assert(CDefaultCopyableOwnership<std::string>);

    static_assert(!CDefaultCopyableOwnership<std::unique_ptr<int>>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool TestEmptyView()
    {
        const ValueView view;

        return Check(!view.HasValue(), "Empty view has no value") &&
               Check(view.NativeType() == nullptr, "Empty view has no native type") &&
               Check(view.TryGet<int>() == nullptr, "Empty view rejects typed access");
    }

    bool TestNativeValue()
    {
        int value = 42;

        const auto view = ValueView::Borrow(value);

        if (!Check(view.HasValue(), "Borrow establishes a view") ||
            !Check(view.NativeType() != nullptr, "Borrow preserves native type information"))
        {
            return false;
        }

        if (!Check(*view.NativeType() == typeid(int), "Native type matches the borrowed object") ||
            !Check(view.TryGet<int>() == std::addressof(value),
                   "Typed access references the original object") ||
            !Check(view.TryGet<double>() == nullptr, "Incompatible typed access is rejected"))
        {
            return false;
        }

        value = 84;

        return Check(*view.TryGet<int>() == 84, "The view observes the original object");
    }

    bool TestConstValue()
    {
        const std::string value{"Universal Engine"};

        const auto view = ValueView::Borrow(value);

        return Check(view.TryGet<std::string>() == std::addressof(value),
                     "Const borrowing preserves the original object") &&
               Check(view.TryGet<std::string_view>() == nullptr,
                     "Typed access does not perform implicit conversions");
    }

    bool TestCustomValue()
    {
        const SCustomValue value{42, "Custom representation"};

        const auto view = ValueView::Borrow(value);

        const auto* retrieved = view.TryGet<SCustomValue>();

        return Check(retrieved != nullptr, "Unknown custom type is supported") &&
               Check(retrieved == std::addressof(value), "Custom object is not copied") &&
               Check(retrieved->Number == 42 && retrieved->Text == "Custom representation",
                     "Custom object preserves its content");
    }

    bool TestNonCopyableValue()
    {
        const auto owner = std::make_unique<int>(42);

        const auto view = ValueView::Borrow(owner);

        const auto* retrieved = view.TryGet<std::unique_ptr<int>>();

        return Check(retrieved == std::addressof(owner), "Non-copyable object can be borrowed") &&
               Check(**retrieved == 42, "Borrowing preserves the owned resource");
    }

    bool TestArrayValue()
    {
        int values[]{1, 2, 3};

        const auto view = ValueView::Borrow(values);

        const auto* retrieved = view.TryGet<int[3]>();

        return Check(retrieved == std::addressof(values), "Array type and extent are preserved") &&
               Check((*retrieved)[2] == 3, "Array content remains accessible") &&
               Check(view.TryGet<int[2]>() == nullptr, "Incompatible array extent is rejected") &&
               Check(view.TryGet<int*>() == nullptr,
                     "Array does not implicitly decay to a pointer");
    }

    bool TestCopiedView()
    {
        int value = 42;

        const auto original = ValueView::Borrow(value);
        const auto copy = original;

        return Check(copy.HasValue(), "Copied view retains its reference") &&
               Check(copy.TryGet<int>() == original.TryGet<int>(),
                     "Copying the view does not copy the object");
    }

    bool TestEmptyMutableView()
    {
        const MutableValueView view;

        const auto readOnly = view.AsReadOnly();

        return Check(!view.HasValue(), "Empty mutable view has no value") &&
               Check(view.NativeType() == nullptr, "Empty mutable view has no native type") &&
               Check(view.TryGet<int>() == nullptr, "Empty mutable view rejects access") &&
               Check(!readOnly.HasValue(), "Empty projection remains empty");
    }

    bool TestMutableView()
    {
        int value = 42;

        const auto view = MutableValueView::Borrow(value);

        if (!Check(view.HasValue(), "Mutable view holds a reference") ||
            !Check(view.NativeType() != nullptr, "Mutable view preserves type information") ||
            !Check(*view.NativeType() == typeid(int), "Mutable native type matches") ||
            !Check(view.TryGet<int>() == std::addressof(value),
                   "Mutable access references the original object") ||
            !Check(view.TryGet<double>() == nullptr, "Mutable access rejects incompatible types"))
        {
            return false;
        }

        *view.TryGet<int>() = 84;

        return Check(value == 84, "Mutable access modifies the original object");
    }

    bool TestMutableArray()
    {
        int values[]{1, 2, 3};

        const auto view = MutableValueView::Borrow(values);

        auto* retrieved = view.TryGet<int[3]>();

        if (!Check(retrieved == std::addressof(values),
                   "Mutable array preserves its type and extent"))
        {
            return false;
        }

        (*retrieved)[1] = 42;

        return Check(values[1] == 42, "Mutable array access modifies the original") &&
               Check(view.TryGet<int[2]>() == nullptr,
                     "Mutable array rejects incompatible extent") &&
               Check(view.TryGet<int*>() == nullptr, "Mutable array does not decay");
    }

    bool TestReadOnlyProjection()
    {
        int value = 42;

        const auto mutableView = MutableValueView::Borrow(value);
        const auto readOnly = mutableView.AsReadOnly();

        if (!Check(readOnly.HasValue(), "Read-only projection retains a reference") ||
            !Check(readOnly.NativeType() == mutableView.NativeType(),
                   "Projection preserves native type identity") ||
            !Check(readOnly.TryGet<int>() == std::addressof(value),
                   "Projection references the original object") ||
            !Check(readOnly.TryGet<double>() == nullptr, "Projection preserves type checking"))
        {
            return false;
        }

        *mutableView.TryGet<int>() = 84;

        return Check(*readOnly.TryGet<int>() == 84,
                     "Read-only projection observes external modifications");
    }

    bool TestEmptyOwnedValue()
    {
        Value value;

        value.Reset();

        return Check(!value.HasValue(), "Empty owner has no value") &&
               Check(value.NativeType() == nullptr, "Empty owner has no native type") &&
               Check(!value.AsReadOnly().HasValue(),
                     "Empty owner produces an empty read-only view") &&
               Check(!value.AsMutable().HasValue(), "Empty owner produces an empty mutable view");
    }

    bool TestOwnedValue()
    {
        auto value = Value::Make<int>(42);

        const auto readOnly = value.AsReadOnly();
        const auto mutableView = value.AsMutable();

        auto* number = mutableView.TryGet<int>();

        if (!Check(value.HasValue(), "Owner contains a value") ||
            !Check(value.NativeType() != nullptr && *value.NativeType() == typeid(int),
                   "Owner preserves native type identity") ||
            !Check(number != nullptr, "Owned value supports typed access") ||
            !Check(readOnly.TryGet<int>() == number, "Both views reference the owned object") ||
            !Check(readOnly.TryGet<double>() == nullptr, "Owned value rejects incompatible access"))
        {
            return false;
        }

        *number = 84;

        return Check(*readOnly.TryGet<int>() == 84, "Owned value preserves modifications");
    }

    bool TestOwnedCustomValue()
    {
        auto value = Value::Make<SCustomValue>(42, "Custom representation");

        const auto& owner = value;

        const auto* retrieved = owner.AsReadOnly().TryGet<SCustomValue>();

        return Check(retrieved != nullptr, "Custom object can be owned") &&
               Check(retrieved->Number == 42 && retrieved->Text == "Custom representation",
                     "Custom object preserves construction arguments");
    }

    bool TestOwnedNonCopyableValue()
    {
        auto value = Value::Make<std::unique_ptr<int>>(std::make_unique<int>(42));

        const auto* retrieved = value.AsReadOnly().TryGet<std::unique_ptr<int>>();

        return Check(retrieved != nullptr && *retrieved != nullptr,
                     "Non-copyable object can be owned") &&
               Check(**retrieved == 42, "Owned resource remains accessible");
    }

    bool TestOwnedLifetime()
    {
        int firstDestructions = 0;
        int secondDestructions = 0;

        {
            auto source = Value::Make<ImmovableValue>(firstDestructions);

            auto destination = Value::Make<ImmovableValue>(secondDestructions);

            const auto* original = source.AsReadOnly().TryGet<ImmovableValue>();

            if (!Check(original != nullptr, "Immovable object can be owned"))
            {
                return false;
            }

            auto transferred = std::move(source);

            if (!Check(!source.HasValue() && source.NativeType() == nullptr,
                       "Move construction empties the source") ||
                !Check(transferred.AsReadOnly().TryGet<ImmovableValue>() == original,
                       "Move construction preserves object address") ||
                !Check(firstDestructions == 0, "Transfer does not destroy the object"))
            {
                return false;
            }

            destination = std::move(transferred);

            if (!Check(!transferred.HasValue() && transferred.NativeType() == nullptr,
                       "Move assignment empties the source") ||
                !Check(destination.AsReadOnly().TryGet<ImmovableValue>() == original,
                       "Move assignment preserves object address") ||
                !Check(secondDestructions == 1, "Move assignment destroys previous ownership"))
            {
                return false;
            }

            destination.Reset();
            destination.Reset();

            if (!Check(!destination.HasValue() && destination.NativeType() == nullptr,
                       "Reset empties the owner") ||
                !Check(firstDestructions == 1, "Repeated reset destroys the object exactly once"))
            {
                return false;
            }

            auto scoped = Value::Make<ImmovableValue>(firstDestructions);

            if (!Check(scoped.HasValue(), "Scoped ownership is established"))
            {
                return false;
            }
        }

        return Check(firstDestructions == 2, "Owner destruction releases its object") &&
               Check(secondDestructions == 1, "Replaced object is not destroyed twice");
    }

    bool TestClonePolicy()
    {
        const Value empty;

        const auto unsupportedEmpty = empty.Clone();

        const auto number = Value::Make<int>(42);
        const auto unsupportedNumber = number.Clone();

        const auto container = Value::Make<std::vector<std::unique_ptr<int>>>();

        const auto unsupportedContainer = container.Clone();

        return Check(!empty.CanClone(), "Empty owner cannot be cloned") &&
               Check(!unsupportedEmpty && unsupportedEmpty.error() ==
                                              ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Empty clone reports invalid state") &&
               Check(!number.CanClone(), "Ordinary construction does not enable cloning") &&
               Check(!unsupportedNumber &&
                         unsupportedNumber.error() ==
                             std::make_error_code(std::errc::operation_not_supported),
                     "Disabled clone reports unsupported operation") &&
               Check(container.HasValue() && !container.CanClone(),
                     "Container of non-copyable objects can be owned") &&
               Check(!unsupportedContainer &&
                         unsupportedContainer.error() ==
                             std::make_error_code(std::errc::operation_not_supported),
                     "Unsupported container copy is not instantiated");
    }

    bool TestClone()
    {
        auto original = Value::MakeCopyable<std::string>("Universal Engine");

        if (!Check(original.CanClone(), "Explicit construction enables cloning"))
        {
            return false;
        }

        auto cloned = original.Clone();

        if (!Check(cloned.has_value(), "Clone returns a new owner") ||
            !Check(cloned->CanClone(), "Clone preserves its operation policy"))
        {
            return false;
        }

        const auto* originalText = original.AsReadOnly().TryGet<std::string>();

        auto* clonedText = cloned->AsMutable().TryGet<std::string>();

        if (!Check(originalText != nullptr && clonedText != nullptr,
                   "Both owners preserve their native type") ||
            !Check(originalText != clonedText, "Clone owns a distinct native object") ||
            !Check(*originalText == *clonedText, "Clone preserves the original content"))
        {
            return false;
        }

        *clonedText = "Modified";

        return Check(*originalText == "Universal Engine",
                     "Modifying the clone preserves the original string") &&
               Check(*clonedText == "Modified", "Clone remains independently mutable");
    }

    bool TestCloneFailure()
    {
        const auto original = Value::MakeCopyable<SThrowingCopy>();

        bool exceptionCaught = false;

        try
        {
            [[maybe_unused]] const auto cloned = original.Clone();
        }
        catch (const std::runtime_error&)
        {
            exceptionCaught = true;
        }

        const auto* retrieved = original.AsReadOnly().TryGet<SThrowingCopy>();

        return Check(exceptionCaught, "Copy exception must propagate") &&
               Check(original.HasValue(), "Failed clone preserves original ownership") &&
               Check(original.CanClone(), "Failed clone preserves operation availability") &&
               Check(retrieved != nullptr && retrieved->Number == 42,
                     "Failed clone preserves this original object's content");
    }

    bool TestConstructionFailure()
    {
        int destructionCount = 0;
        bool exceptionCaught = false;

        try
        {
            [[maybe_unused]] const auto constructed =
                Value::Make<SThrowingConstruction>(destructionCount);
        }
        catch (const std::runtime_error&)
        {
            exceptionCaught = true;
        }

        return Check(exceptionCaught, "Construction exception must propagate") &&
               Check(destructionCount == 1, "Failed construction destroys constructed members");
    }

    bool TestExtendedAlignment()
    {
        auto value = Value::MakeCopyable<SAlignedValue>();

        auto* retrieved = value.AsMutable().TryGet<SAlignedValue>();

        if (!Check(retrieved != nullptr, "Over-aligned object can be owned") ||
            !Check(reinterpret_cast<std::uintptr_t>(retrieved) % alignof(SAlignedValue) == 0,
                   "Owned object satisfies extended alignment"))
        {
            return false;
        }

        retrieved->Bytes[0] = std::byte{42};

        auto cloned = value.Clone();

        if (!Check(cloned.has_value(), "Over-aligned object can be cloned"))
        {
            return false;
        }

        const auto* clonedValue = cloned->AsReadOnly().TryGet<SAlignedValue>();

        return Check(clonedValue != nullptr, "Clone preserves over-aligned native type") &&
               Check(reinterpret_cast<std::uintptr_t>(clonedValue) % alignof(SAlignedValue) == 0,
                     "Cloned object satisfies extended alignment") &&
               Check(clonedValue->Bytes[0] == std::byte{42},
                     "Over-aligned clone preserves content");
    }

    bool TestCrossTypeTransfer()
    {
        int destructionCount = 0;

        auto destination = Value::Make<ImmovableValue>(destructionCount);

        auto source = Value::MakeCopyable<std::string>("Universal Engine");

        const auto borrowed = source.AsReadOnly();

        const auto* original = borrowed.TryGet<std::string>();

        if (!Check(original != nullptr, "Borrowed string is accessible before transfer"))
        {
            return false;
        }

        destination = std::move(source);

        return Check(destructionCount == 1,
                     "Transfer destroys the previous object of another type") &&
               Check(!source.HasValue() && !source.CanClone(), "Transferred source is empty") &&
               Check(destination.CanClone(), "Transfer preserves the incoming operation policy") &&
               Check(destination.AsReadOnly().TryGet<ImmovableValue>() == nullptr,
                     "Previous native type is no longer available") &&
               Check(destination.AsReadOnly().TryGet<std::string>() == original,
                     "Transfer preserves the incoming object address") &&
               Check(borrowed.TryGet<std::string>() == original,
                     "Existing borrow remains valid after ownership transfer");
    }
} // namespace

int main()
{
    const bool emptyPassed = TestEmptyView();
    const bool nativePassed = TestNativeValue();
    const bool constPassed = TestConstValue();
    const bool customPassed = TestCustomValue();
    const bool nonCopyablePassed = TestNonCopyableValue();
    const bool arrayPassed = TestArrayValue();
    const bool copyPassed = TestCopiedView();
    const bool emptyMutablePassed = TestEmptyMutableView();
    const bool mutablePassed = TestMutableView();
    const bool mutableArrayPassed = TestMutableArray();
    const bool projectionPassed = TestReadOnlyProjection();
    const bool emptyOwnedPassed = TestEmptyOwnedValue();
    const bool ownedPassed = TestOwnedValue();
    const bool ownedCustomPassed = TestOwnedCustomValue();
    const bool ownedNonCopyablePassed = TestOwnedNonCopyableValue();
    const bool ownedLifetimePassed = TestOwnedLifetime();
    const bool clonePolicyPassed = TestClonePolicy();
    const bool clonePassed = TestClone();
    const bool cloneFailurePassed = TestCloneFailure();
    const bool constructionFailurePassed = TestConstructionFailure();
    const bool alignmentPassed = TestExtendedAlignment();
    const bool crossTypeTransferPassed = TestCrossTypeTransfer();

    std::cout << "ValueView: size=" << sizeof(ValueView) << ", alignment=" << alignof(ValueView)
              << " bytes\n";

    std::cout << "MutableValueView: size=" << sizeof(MutableValueView)
              << ", alignment=" << alignof(MutableValueView) << " bytes\n";

    std::cout << "Value: size=" << sizeof(Value) << ", alignment=" << alignof(Value) << " bytes\n";

    if (!emptyPassed || !nativePassed || !constPassed || !customPassed || !nonCopyablePassed ||
        !arrayPassed || !copyPassed || !emptyMutablePassed || !mutablePassed ||
        !mutableArrayPassed || !projectionPassed || !emptyOwnedPassed || !ownedPassed ||
        !ownedCustomPassed || !ownedNonCopyablePassed || !ownedLifetimePassed ||
        !clonePolicyPassed || !clonePassed || !cloneFailurePassed || !constructionFailurePassed ||
        !alignmentPassed || !crossTypeTransferPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All information tests passed.\n";

    return EXIT_SUCCESS;
}
