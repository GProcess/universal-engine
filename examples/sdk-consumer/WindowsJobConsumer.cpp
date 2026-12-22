#include <ue/isolation/detail/WindowsAdmission.hpp>
#include <ue/isolation/detail/WindowsJob.hpp>
#include <ue/isolation/detail/WindowsToken.hpp>

#include <cstdlib>
#include <iostream>
#include <source_location>
#include <type_traits>

namespace
{
    using namespace ue::isolation;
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
    bool Authorize(const SIsolationRequest&, EAdmissionPhase phase, void* context) noexcept
    {
        ++*static_cast<unsigned int*>(context);
        return phase == EAdmissionPhase::InitialAuthority;
    }

    void RefusalTests()
    {
        unsigned int calls = 0;
        SIsolationRequest request{};
        const SIsolationPolicy policy{&Authorize, &calls};
        const auto invalid = CheckWindowsAdmission(request, policy);
        Check(!invalid && invalid.error().Reason == EAdmissionReason::InvalidRequest);
        Check(calls == 0);

        request.Subject.Artifact[0] = std::byte{1};
        request.Subject.LaunchPlan[31] = std::byte{2};
        request.Profile.Limits = {1024, 1000, 2000, 1, 16, 0};
        const auto denied = CheckWindowsAdmission(request, {});
        Check(!denied && denied.error().Reason == EAdmissionReason::AuthorityDenied);
        Check(calls == 0);

        for (const auto trust : {ESubjectTrust::Untrusted, ESubjectTrust::Trusted})
        {
            request.Subject.Trust = trust;
            const auto unsupported = CheckWindowsAdmission(request, policy);
            Check(!unsupported && unsupported.error().Phase == EAdmissionPhase::Capability);
            Check(unsupported.error().Reason == EAdmissionReason::MissingGuarantees);
            Check(unsupported.error().Missing == RequiredV1);
            Check(unsupported.error().Error == std::errc::not_supported);
        }
        Check(calls == 2);
    }

#if defined(_WIN32)
    void TokenTests()
    {
        Check(!VerifyWindowsLpacToken(nullptr, nullptr));
        HANDLE token = nullptr;
        Check(::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token));
        alignas(DWORD) std::array<std::byte, SECURITY_MAX_SID_SIZE> sid{};
        DWORD size = static_cast<DWORD>(sid.size());
        Check(::CreateWellKnownSid(WinWorldSid, nullptr, sid.data(), &size));
        const auto refused = VerifyWindowsLpacToken(token, sid.data());
        Check(::CloseHandle(token));
        Check(!refused);
    }

    static_assert(!std::is_copy_constructible_v<WindowsJob>);
    static_assert(std::is_nothrow_move_constructible_v<WindowsJob>);
    static_assert(!std::is_move_assignable_v<WindowsJob>);
#endif
} // namespace

int main()
{
    Check(ValidWindowsJobLimits(Valid));
    RefusalTests();
#if defined(_WIN32)
    TokenTests();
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
