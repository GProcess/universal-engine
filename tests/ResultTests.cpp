#include <ue/Version.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <cstdint>
#include <cstdlib>
#include <expected>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    static_assert(std::is_same_v<ue::TResult<int>, std::expected<int, std::error_code>>);

    static_assert(std::is_same_v<ue::TResult<void>, std::expected<void, std::error_code>>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    [[nodiscard]] ue::TResult<std::uint32_t> Divide(std::uint32_t dividend,
                                                    std::uint32_t divisor) noexcept
    {
        if (divisor == 0)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        return dividend / divisor;
    }

    bool TestSuccessfulResults()
    {
        const ue::TResult<int> result = 42;
        const ue::TResult<int> copy = result;
        const ue::TResult<bool> falseResult = false;
        const ue::TResult<int> defaultResult{};

        return Check(result.has_value(), "Successful result contains a value") &&
               Check(static_cast<bool>(result), "Successful result is truthy") &&
               Check(result.value() == 42, "Successful value is preserved") &&
               Check(copy.has_value() && *copy == 42, "Copy preserves the successful value") &&
               Check(falseResult.has_value() && !*falseResult,
                     "False value does not represent failure") &&
               Check(defaultResult.has_value() && *defaultResult == 0,
                     "Default integer result contains zero");
    }

    bool TestFailedResults()
    {
        const auto engineError = ue::make_error_code(ue::EErrorCode::InvalidState);

        const auto standardError = std::make_error_code(std::errc::invalid_argument);

        const ue::TResult<int> result = std::unexpected(engineError);
        const ue::TResult<int> copy = result;
        const ue::TResult<int> standardResult = std::unexpected(standardError);

        return Check(!result.has_value(), "Failed result contains no value") &&
               Check(!result, "Failed result is falsy") &&
               Check(result.error() == engineError, "Engine error identity is preserved") &&
               Check(static_cast<bool>(result.error()),
                     "Engine failure contains a nonzero error") &&
               Check(!copy && copy.error() == engineError, "Copy preserves the failed state") &&
               Check(!standardResult && standardResult.error() == std::errc::invalid_argument,
                     "Standard error condition is preserved");
    }

    bool TestVoidResults()
    {
        const ue::TResult<void> success{};

        const ue::TResult<void> failure =
            std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));

        return Check(success.has_value(), "Void success is supported") &&
               Check(static_cast<bool>(success), "Void success is truthy") &&
               Check(!failure.has_value(), "Void failure is supported") &&
               Check(failure.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Void failure preserves its error");
    }

    bool TestMoveOnlyResults()
    {
        using ValueType = std::unique_ptr<int>;

        static_assert(!std::is_copy_constructible_v<ue::TResult<ValueType>>);
        static_assert(std::is_move_constructible_v<ue::TResult<ValueType>>);

        ue::TResult<ValueType> result = std::make_unique<int>(42);

        const auto* address = result->get();

        auto moved = std::move(result);

        return Check(moved.has_value(), "Moved result remains successful") &&
               Check(moved->get() == address, "Ownership is transferred") &&
               Check(**moved == 42, "Moved value is preserved") &&
               Check(result.has_value() && result->get() == nullptr,
                     "Source retains its state with a moved-from value");
    }

    bool TestValueLifetime()
    {
        std::weak_ptr<int> observer;

        {
            ue::TResult<std::shared_ptr<int>> result = std::make_shared<int>(42);

            observer = *result;

            if (!Check(!observer.expired(), "Successful result owns its stored value"))
            {
                return false;
            }

            result = std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));

            if (!Check(!result.has_value(), "Assignment transitions success to failure") ||
                !Check(observer.expired(), "Replacing the value releases its ownership"))
            {
                return false;
            }

            result = std::make_shared<int>(43);

            observer = *result;

            if (!Check(result.has_value(), "Assignment transitions failure to success") ||
                !Check(!observer.expired(), "Result owns the replacement value"))
            {
                return false;
            }
        }

        return Check(observer.expired(), "Result destruction releases its owned value");
    }

    bool TestZeroErrorSemantics()
    {
        const ue::TResult<int> result = std::unexpected(std::error_code{});

        return Check(!result.has_value(), "Expected state is independent of error code value") &&
               Check(!result.error(), "Native expected permits a zero-valued error");
    }

    bool TestNativeContract()
    {
        const auto success = Divide(84, 2);
        const auto failure = Divide(84, 0);

        return Check(success.has_value() && *success == 42,
                     "Native contract returns the calculated value") &&
               Check(!failure.has_value(), "Native contract rejects a zero divisor") &&
               Check(failure.error() == std::errc::invalid_argument,
                     "Native contract returns the appropriate error") &&
               Check(static_cast<bool>(failure.error()),
                     "Native contract failure contains a nonzero error");
    }

    template <typename ValueType> void PrintLayout(std::string_view name)
    {
        std::cout << name << ": size=" << sizeof(ue::TResult<ValueType>)
                  << ", alignment=" << alignof(ue::TResult<ValueType>) << " bytes\n";
    }
} // namespace

int main()
{
    const bool successPassed = TestSuccessfulResults();
    const bool failurePassed = TestFailedResults();
    const bool voidPassed = TestVoidResults();
    const bool movePassed = TestMoveOnlyResults();
    const bool lifetimePassed = TestValueLifetime();
    const bool zeroErrorPassed = TestZeroErrorSemantics();
    const bool contractPassed = TestNativeContract();

    std::cout << "__cpp_lib_expected: " << __cpp_lib_expected << '\n';

    PrintLayout<void>("TResult<void>");
    PrintLayout<bool>("TResult<bool>");
    PrintLayout<std::uint32_t>("TResult<uint32_t>");
    PrintLayout<std::uint64_t>("TResult<uint64_t>");
    PrintLayout<ue::SVersion>("TResult<SVersion>");
    PrintLayout<std::unique_ptr<int>>("TResult<unique_ptr<int>>");
    PrintLayout<std::string>("TResult<string>");

    if (!successPassed || !failurePassed || !voidPassed || !movePassed || !lifetimePassed ||
        !zeroErrorPassed || !contractPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All result tests passed.\n";

    return EXIT_SUCCESS;
}
