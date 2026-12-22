#include <ue/isolation/detail/WindowsJob.hpp>

#include <cstdlib>
#include <iostream>
#include <source_location>
#include <type_traits>

namespace
{
    using namespace ue::isolation::detail;

    template <typename Condition>
    void Check(const Condition& condition,
               std::source_location where = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Windows job check failed at line " << where.line() << '\n';
            if constexpr (requires { condition.error().message(); })
                std::cerr << condition.error().message() << '\n';
            std::abort();
        }
    }

    constexpr SWindowsJobLimits Valid{64 * 1024 * 1024, 5000, 1};
    static_assert(ValidWindowsJobLimits(Valid));
    static_assert(!ValidWindowsJobLimits({}));
    static_assert(!ValidWindowsJobLimits({Valid.CommitBytes, 0, Valid.ActiveProcesses}));
    static_assert(!ValidWindowsJobLimits({Valid.CommitBytes, Valid.UserTimeMilliseconds, 0}));
    static_assert(!ValidWindowsJobLimits({0, Valid.UserTimeMilliseconds, Valid.ActiveProcesses}));
    static_assert(!ValidWindowsJobLimits(
        {Valid.CommitBytes, std::numeric_limits<std::uint64_t>::max(), 1}));
#if defined(_WIN32)
    static_assert(!std::is_copy_constructible_v<WindowsJob>);
    static_assert(std::is_nothrow_move_constructible_v<WindowsJob>);
    static_assert(!std::is_move_assignable_v<WindowsJob>);
#endif
} // namespace

int main()
{
    Check(ValidWindowsJobLimits(Valid));
#if defined(_WIN32)
    auto invalid = WindowsJob::Create({});
    Check(!invalid && invalid.error() == std::errc::invalid_argument);

    for (unsigned int attempt = 0; attempt < 16; ++attempt)
    {
        auto prepared = WindowsJob::Create(Valid);
        Check(prepared);
        Check(prepared->Verify());
        auto owned = std::move(*prepared);
        Check(!prepared->Verify());
        Check(owned.Verify());
    }
    std::cout << "Native empty Windows job settings: OK\n";
#else
    std::cout << "Windows job value validation: OK (native job Windows only)\n";
#endif
}
