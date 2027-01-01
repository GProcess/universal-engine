#include "../development/src/ToolOutput.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <type_traits>
#include <vector>

namespace
{
    using namespace ue::development::detail;
    static_assert(!std::is_copy_constructible_v<OutputCapture>);
    static_assert(!std::is_move_constructible_v<OutputCapture>);

    bool Check(bool value, const char* message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }
} // namespace

int main()
{
    using enum EOutputObservation;
    std::array<std::byte, 2> storage{};
    const std::array bytes{std::byte{0}, std::byte{255}, std::byte{7}};
    OutputCapture capture(storage, 4);
    OutputCapture other({}, 1);
    bool ok = Check(capture.Valid() && other.Valid(), "valid independent streams");
    ok &= Check(capture.Observe(std::span{bytes}.first(1)) == WithinBudget &&
                    capture.Observe(std::span{bytes}.subspan(1)) == WithinBudget &&
                    capture.Observed() == 3 && capture.Truncated() &&
                    capture.Retained().size() == 2 && capture.Retained()[0] == bytes[0] &&
                    capture.Retained()[1] == bytes[1],
                "ordered binary prefix and truncation");
    ok &= Check(capture.Observe(std::span{bytes}.first(1)) == WithinBudget &&
                    capture.Observed() == 4 && capture.Observe({}) == WithinBudget,
                "exact observed boundary");
    ok &= Check(capture.Observe(bytes) == Exceeded && capture.Observe(bytes) == Exceeded &&
                    capture.Observed() == 10 && !capture.CountSaturated() &&
                    capture.Retained()[1] == bytes[1],
                "continued accounting during cleanup without overwriting prefix");
    ok &= Check(other.Observed() == 0 && !other.Truncated() &&
                    other.Observe(std::span{bytes}.first(1)) == WithinBudget &&
                    other.Retained().empty() && other.Truncated() &&
                    other.Observe(bytes) == Exceeded,
                "zero retention and independent stream");
    OutputCapture zero({}, 0);
    ok &= Check(zero.Observe({}) == WithinBudget && zero.Observe(bytes) == Exceeded,
                "zero observed budget");
    OutputCapture invalid(storage, 1);
    ok &= Check(!invalid.Valid() && invalid.Observe(bytes) == Invalid &&
                    invalid.Observed() == 0 && invalid.Retained().empty(),
                "retention above observed budget refused without mutation");
    std::vector<std::byte> maximum(MaximumRetainedOutput + 1);
    OutputCapture tooMuchRetention(maximum, MaximumObservedOutput);
    OutputCapture tooMuchObservation({}, MaximumObservedOutput + 1);
    OutputCapture exact(std::span{maximum}.first(MaximumRetainedOutput), MaximumObservedOutput);
    ok &= Check(!tooMuchRetention.Valid() && !tooMuchObservation.Valid() && exact.Valid(),
                "configured ceilings");
    const std::vector<std::byte> block(MaximumRetainedOutput, std::byte{42});
    for (unsigned index = 0; index < 16; ++index)
        ok &= Check(exact.Observe(block) == WithinBudget, "bounded full-size observation");
    ok &= Check(exact.Observed() == MaximumObservedOutput &&
                    exact.Retained().size() == MaximumRetainedOutput &&
                    exact.Retained().back() == std::byte{42} &&
                    exact.Observe(std::span{bytes}.first(1)) == Exceeded,
                "maximum observed boundary plus one");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
