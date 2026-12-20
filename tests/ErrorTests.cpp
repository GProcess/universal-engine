#include <ue/foundation/Error.hpp>

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>

namespace
{
    class TestErrorCategory final : public std::error_category
    {
    public:
        const char* name() const noexcept override
        {
            return "test";
        }

        std::string message(int) const override
        {
            return "Custom error";
        }
    };

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool TestEngineErrors()
    {
        const std::error_code noError = ue::EErrorCode::None;
        const std::error_code error = ue::EErrorCode::InvalidState;
        const std::error_code copy = error;
        const std::error_code unknown{999, error.category()};
        const std::error_code duplicate = ue::EErrorCode::AlreadyExists;
        const std::error_code missing = ue::EErrorCode::NotFound;
        const std::error_code ambiguous = ue::EErrorCode::Ambiguous;

        if (!Check(duplicate.value() == 2 && duplicate.message() == "Already exists" &&
                       missing.value() == 3 && missing.message() == "Not found" &&
                       ambiguous.value() == 4 && ambiguous.message() == "Ambiguous" &&
                       ambiguous != missing && ambiguous != duplicate &&
                       &ambiguous.category() == &error.category() && duplicate != missing &&
                       &duplicate.category() == &error.category() &&
                       &missing.category() == &error.category(),
                   "Stable generic identity lookup errors"))
        {
            return false;
        }

        return Check(!noError, "Zero code represents no error") &&
               Check(noError.value() == 0, "Zero code value") &&
               Check(noError.message() == "No error", "Zero code message") &&
               Check(static_cast<bool>(error), "Nonzero code represents an error") &&
               Check(error.value() == 1, "Stable invalid state code") &&
               Check(error.message() == "Invalid state", "Invalid state message") &&
               Check(copy == error, "Copied error preserves identity") &&
               Check(error == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Explicit and implicit construction are equivalent") &&
               Check(&noError.category() == &error.category(),
                     "Engine errors share the same category") &&
               Check(std::string_view{error.category().name()} == "universal_engine",
                     "Engine category name") &&
               Check(unknown.message() == "Unknown Universal Engine error",
                     "Unknown code diagnostic");
    }

    bool TestStandardErrors()
    {
        const auto genericError = std::make_error_code(std::errc::permission_denied);
        const std::error_code systemError{42, std::system_category()};

        return Check(genericError == std::errc::permission_denied,
                     "Standard error condition is preserved") &&
               Check(&genericError.category() == &std::generic_category(),
                     "Generic error category is preserved") &&
               Check(systemError.value() == 42, "System error value is preserved") &&
               Check(&systemError.category() == &std::system_category(),
                     "System error category is preserved");
    }

    bool TestCustomErrorDomain()
    {
        static const TestErrorCategory category{};

        const std::error_code customError{1, category};
        const std::error_code engineError = ue::EErrorCode::InvalidState;

        return Check(customError.value() == engineError.value(),
                     "Different domains may use the same numeric code") &&
               Check(customError != engineError,
                     "Different domains preserve distinct error identities") &&
               Check(customError.message() == "Custom error", "Custom diagnostic is supported");
    }
} // namespace

int main()
{
    const bool enginePassed = TestEngineErrors();
    const bool standardPassed = TestStandardErrors();
    const bool customPassed = TestCustomErrorDomain();

    std::cout << "sizeof(std::error_code): " << sizeof(std::error_code) << " bytes\n"
              << "alignof(std::error_code): " << alignof(std::error_code) << " bytes\n";

    if (!enginePassed || !standardPassed || !customPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All error tests passed.\n";

    return EXIT_SUCCESS;
}
