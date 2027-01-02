#include "../development/src/WindowsToolJob.hpp"

#if defined(_WIN32)
#include <ue/execution/Temporal.hpp>

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

namespace
{
    using ue::development::detail::WindowsToolJob;

    static_assert(!std::is_copy_constructible_v<WindowsToolJob>);
    static_assert(std::is_nothrow_move_constructible_v<WindowsToolJob>);

    bool Check(bool result, const char* message)
    {
        if (!result)
            std::cerr << "Failed: " << message << '\n';
        return result;
    }

    struct SAttributeOwner
    {
        LPPROC_THREAD_ATTRIBUTE_LIST List;
        ~SAttributeOwner()
        {
            ::DeleteProcThreadAttributeList(List);
        }
    };

    // Independent test cleanup: the fixture process is never resumed.
    struct SChildOwner
    {
        PROCESS_INFORMATION Info{};
        ~SChildOwner()
        {
            if (Info.hThread)
                ::CloseHandle(Info.hThread);
            if (Info.hProcess)
            {
                if (::WaitForSingleObject(Info.hProcess, 0) != WAIT_OBJECT_0)
                {
                    (void)::TerminateProcess(Info.hProcess, 1);
                    (void)::WaitForSingleObject(Info.hProcess, 5000);
                }
                ::CloseHandle(Info.hProcess);
            }
        }
    };
} // namespace

int main()
{
    using namespace std::chrono_literals;
    bool ok = Check(!WindowsToolJob::Create(0), "zero process limit refused");
    auto created = WindowsToolJob::Create(1);
    if (!created)
    {
        std::cerr << "Cannot create private job: " << created.error().message() << '\n';
        return EXIT_FAILURE;
    }
    auto job = std::move(*created);
    ok &= Check(!created->VerifyLimits() && !created->ActiveProcesses(), "moved job refused");
    ok &= Check(job.VerifyEmptyBeforeCreation().has_value(), "actual empty limited job");
    ok &= Check(!job.BindCreation(nullptr), "missing attribute list refused");
    ok &= Check(!job.VerifyInitialProcess(::GetCurrentProcess()), "unowned host refused");

    SIZE_T size = 0;
    (void)::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    if (size == 0)
        return EXIT_FAILURE;
    std::vector<std::max_align_t> storage((size + sizeof(std::max_align_t) - 1) /
                                          sizeof(std::max_align_t));
    auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!::InitializeProcThreadAttributeList(list, 1, 0, &size))
        return EXIT_FAILURE;
    const SAttributeOwner attributes{list};
    if (!job.BindCreation(list))
        return EXIT_FAILURE;

    std::wstring executable(32768, L'\0');
    const DWORD length =
        ::GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (length == 0 || length >= executable.size())
        return EXIT_FAILURE;
    executable.resize(length);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = static_cast<DWORD>(sizeof(startup));
    startup.lpAttributeList = list;
    SChildOwner child;
    // Create the test binary suspended, atomically in the job. No fixture
    // user code or loader entry point is resumed by this test.
    if (!::CreateProcessW(executable.c_str(), nullptr, nullptr, nullptr, FALSE,
                          EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED | CREATE_NO_WINDOW,
                          nullptr, nullptr, &startup.StartupInfo, &child.Info))
    {
        std::cerr << "Suspended job fixture creation failed: " << ::GetLastError() << '\n';
        return EXIT_FAILURE;
    }
    // Close the primary thread handle explicitly at the creation boundary.
    // The independent cleanup owner retains it if CloseHandle fails.
    if (!::CloseHandle(child.Info.hThread))
        return EXIT_FAILURE;
    child.Info.hThread = nullptr;
    ok &= Check(job.VerifyInitialProcess(child.Info.hProcess).has_value(),
                "membership verified before resume");
    const auto active = job.ActiveProcesses();
    ok &= Check(active && *active == 1, "one active process in job");
    ok &= Check(!job.VerifyEmptyBeforeCreation(), "nonempty job not reusable");
    ok &= Check(job.Terminate().has_value(), "tree termination requested");
    ok &= Check(::WaitForSingleObject(child.Info.hProcess, 5000) == WAIT_OBJECT_0,
                "native root exit observed");
    const auto deadline = ue::execution::MonotonicClock::now() + 5s;
    for (;;)
    {
        const auto remaining = job.ActiveProcesses();
        if (!remaining)
        {
            ok = Check(false, "tree accounting failed");
            break;
        }
        if (*remaining == 0)
            break;
        if (ue::execution::IsExpired(deadline, ue::execution::MonotonicClock::now()))
        {
            ok = Check(false, "tree emptiness not observed");
            break;
        }
        ::Sleep(1);
    }
    ok &= Check(!job.VerifyEmptyBeforeCreation(), "spent job not reusable");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
#endif
