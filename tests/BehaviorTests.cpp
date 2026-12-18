#include <ue/foundation/Error.hpp>

#include "behavior/ReadUpTo.hpp"

#include <array>
#include <concepts>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <ios>
#include <iostream>
#include <span>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <string_view>
#include <system_error>

namespace
{
    class FailingBuffer final : public std::streambuf
    {
    protected:
        std::streamsize xsgetn(char*, std::streamsize) override
        {
            throw std::runtime_error("Simulated input failure");
        }
    };

    class PartiallyFailingBuffer final : public std::streambuf
    {
    protected:
        std::streamsize xsgetn(char* destination, std::streamsize count) override
        {
            if (count > 0)
            {
                destination[0] = 'X';
            }

            throw std::runtime_error("Simulated partial input failure");
        }
    };

    static_assert(
        std::invocable<decltype(&ue::behavior::ReadUpTo), std::istream&, std::span<char>>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool TestCompleteRead()
    {
        const std::string content{"A\0B", 3};

        std::istringstream input{content};
        std::array<char, 3> buffer{};

        const auto result = ue::behavior::ReadUpTo(input, buffer);

        if (!Check(result.has_value(), "Complete read succeeds") ||
            !Check(*result == buffer.size(), "Complete read reports the correct size") ||
            !Check(std::string_view{buffer.data(), buffer.size()} == std::string_view{content},
                   "Complete read preserves binary content") ||
            !Check(!input.bad(), "Complete read produces no bad state"))
        {
            return false;
        }

        buffer.fill('#');

        const auto end = ue::behavior::ReadUpTo(input, buffer);

        if (!Check(end.has_value() && *end == 0, "Read after exact consumption returns zero") ||
            !Check(input.eof() && !input.bad(), "Read after exact consumption establishes EOF") ||
            !Check(std::string_view{buffer.data(), buffer.size()} == "###",
                   "EOF preserves the destination"))
        {
            return false;
        }

        const auto repeated = ue::behavior::ReadUpTo(input, buffer);

        return Check(repeated.has_value() && *repeated == 0, "Repeated EOF returns zero") &&
               Check(std::string_view{buffer.data(), buffer.size()} == "###",
                     "Repeated EOF preserves the destination");
    }

    bool TestPartialReadAndEndOfStream()
    {
        std::istringstream input{"ABC"};
        std::array<char, 5> buffer{'#', '#', '#', '#', '#'};

        const auto result = ue::behavior::ReadUpTo(input, buffer);

        if (!Check(result.has_value(), "Partial read succeeds") ||
            !Check(*result == 3, "Partial read reports its actual size") ||
            !Check(std::string_view{buffer.data(), buffer.size()} == "ABC##",
                   "Partial read preserves the unused destination") ||
            !Check(input.eof() && !input.bad(), "Partial read establishes end of stream"))
        {
            return false;
        }

        const auto repeated = ue::behavior::ReadUpTo(input, buffer);

        return Check(repeated.has_value() && *repeated == 0,
                     "Reading at end of stream succeeds with zero") &&
               Check(std::string_view{buffer.data(), buffer.size()} == "ABC##",
                     "Reading at end of stream preserves the destination");
    }

    bool TestEmptyDestination()
    {
        std::istringstream input{"ABC"};

        char first{};
        input.read(&first, 1);

        if (!Check(first == 'A' && input.gcount() == 1, "Initial stream read succeeds"))
        {
            return false;
        }

        const auto previousState = input.rdstate();
        const auto previousCount = input.gcount();

        const auto result = ue::behavior::ReadUpTo(input, std::span<char>{});

        if (!Check(result.has_value() && *result == 0, "Empty destination succeeds with zero") ||
            !Check(input.rdstate() == previousState && input.gcount() == previousCount,
                   "Empty destination preserves stream state") ||
            !Check(input.peek() == 'B', "Empty destination does not consume input"))
        {
            return false;
        }

        input.setstate(std::ios_base::badbit);

        const auto emptyFailed = ue::behavior::ReadUpTo(input, std::span<char>{});

        return Check(emptyFailed.has_value() && *emptyFailed == 0 && input.bad(),
                     "Empty destination remains a no-op on a failed stream");
    }

    bool TestFailedStates()
    {
        std::array<char, 1> buffer{'#'};

        std::istringstream failed{"A"};
        failed.setstate(std::ios_base::failbit);

        const auto failedResult = ue::behavior::ReadUpTo(failed, buffer);

        std::istringstream bad{"A"};
        bad.setstate(std::ios_base::badbit | std::ios_base::eofbit);

        const auto badResult = ue::behavior::ReadUpTo(bad, buffer);

        std::istringstream exceptional{"A"};
        exceptional.exceptions(std::ios_base::failbit);

        const auto exceptionalResult = ue::behavior::ReadUpTo(exceptional, buffer);

        return Check(!failedResult &&
                         failedResult.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Failed stream without EOF is rejected") &&
               Check(!badResult && badResult.error() == std::errc::io_error,
                     "Bad stream takes precedence over EOF") &&
               Check(!exceptionalResult && exceptionalResult.error() == std::errc::invalid_argument,
                     "Unsupported exception mask is rejected") &&
               Check(exceptional.exceptions() == std::ios_base::failbit &&
                         exceptional.peek() == 'A',
                     "Rejected invocation preserves stream configuration and input") &&
               Check(buffer.front() == '#', "Rejected invocations preserve the destination");
    }

    bool TestInputFailure()
    {
        FailingBuffer source;
        std::istream input{&source};
        std::array<char, 4> buffer{};

        const auto result = ue::behavior::ReadUpTo(input, buffer);

        return Check(!result && result.error() == std::errc::io_error,
                     "Input failure produces an explicit error") &&
               Check(input.bad(), "Underlying input failure establishes bad state");
    }

    bool TestPartialInputFailure()
    {
        PartiallyFailingBuffer source;
        std::istream input{&source};
        std::array<char, 4> buffer{'#', '#', '#', '#'};

        const auto result = ue::behavior::ReadUpTo(input, buffer);

        return Check(!result && result.error() == std::errc::io_error,
                     "Partial input failure returns an explicit error") &&
               Check(input.bad(), "Partial input failure establishes bad state") &&
               Check(std::string_view{buffer.data(), buffer.size()} == "X###",
                     "Input failure may preserve partial destination effects");
    }

    bool TestGenericInvocation()
    {
        std::istringstream input{"AB"};
        std::array<char, 1> buffer{};

        const auto first = std::invoke(&ue::behavior::ReadUpTo, input, std::span<char>{buffer});

        if (!Check(first.has_value() && *first == 1, "Generic function invocation succeeds") ||
            !Check(buffer.front() == 'A', "Generic function invocation preserves behavior"))
        {
            return false;
        }

        const auto read = [&input](std::span<char> destination)
        { return ue::behavior::ReadUpTo(input, destination); };

        const auto second = std::invoke(read, std::span<char>{buffer});

        return Check(second.has_value() && *second == 1, "Generic callable invocation succeeds") &&
               Check(buffer.front() == 'B', "Callable invocation preserves behavior");
    }

    bool TestFileIntegration(const char* path)
    {
        constexpr std::string_view FixtureContent = "Universal Engine";

        std::ifstream input{path, std::ios::binary};

        if (!Check(input.is_open(), "File resource acquisition succeeds"))
        {
            return false;
        }

        std::array<char, 32> buffer{};

        const auto result = ue::behavior::ReadUpTo(input, buffer);

        if (!Check(result.has_value() && *result == FixtureContent.size(),
                   "Native behavior reads the owned file resource") ||
            !Check(std::string_view{buffer.data(), *result} == FixtureContent,
                   "Native behavior preserves file content"))
        {
            return false;
        }

        const auto end = ue::behavior::ReadUpTo(input, buffer);

        if (!Check(end.has_value() && *end == 0, "Native file behavior recognizes end of stream"))
        {
            return false;
        }

        input.clear();
        input.close();

        return Check(!input.is_open() && !input.fail(),
                     "Native file resource is explicitly released");
    }
} // namespace

int main(int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "Expected a behavior fixture path.\n";

        return EXIT_FAILURE;
    }

    const bool completePassed = TestCompleteRead();
    const bool partialPassed = TestPartialReadAndEndOfStream();
    const bool emptyPassed = TestEmptyDestination();
    const bool failedPassed = TestFailedStates();
    const bool inputFailurePassed = TestInputFailure();
    const bool partialFailurePassed = TestPartialInputFailure();
    const bool invocationPassed = TestGenericInvocation();
    const bool filePassed = TestFileIntegration(argv[1]);

    if (!completePassed || !partialPassed || !emptyPassed || !failedPassed || !inputFailurePassed ||
        !partialFailurePassed || !invocationPassed || !filePassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All behavior tests passed.\n";

    return EXIT_SUCCESS;
}
