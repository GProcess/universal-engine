#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace
{
    // Constant-initialized storage avoids CRT initialization, stack probes
    // and implicit zero-fill calls at the independent raw entry point.
#if !defined(UE_LPAC_WAIT_FIXTURE)
    wchar_t Sentinel[2];
    wchar_t Image[260];
    STARTUPINFOW Startup{};
    PROCESS_INFORMATION Process{};
#endif

    int FixtureMain()
    {
#if defined(UE_LPAC_WAIT_FIXTURE)
        ::Sleep(2000);
        return 99;
#else
        ::SetLastError(ERROR_SUCCESS);
        if (::GetEnvironmentVariableW(L"UE_LPAC_SENTINEL", Sentinel, 2) != 0 ||
            ::GetLastError() != ERROR_ENVVAR_NOT_FOUND)
            return 40;

        // The host creates this file with no access granted to the package.
        const auto privateFile = ::CreateFileW(L"host-only.txt", GENERIC_READ, FILE_SHARE_READ,
                                               nullptr, OPEN_EXISTING, 0, nullptr);
        if (privateFile != INVALID_HANDLE_VALUE)
        {
            ::CloseHandle(privateFile);
            return 41;
        }
        const auto readError = ::GetLastError();
        if (readError != ERROR_ACCESS_DENIED)
            return static_cast<int>(0x10000U | (readError & 0xffffU));

        // A controlled attempt to create another suspended copy of this fixture.
        // Never resume the extra copy, including on an unexpected success.
        const auto size = ::GetModuleFileNameW(nullptr, Image, 260);
        if (!size || size >= 260)
            return 44;
        Startup.cb = static_cast<DWORD>(sizeof(Startup));
        if (::CreateProcessW(Image, nullptr, nullptr, nullptr, FALSE,
                             CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &Startup,
                             &Process))
        {
            (void)::TerminateProcess(Process.hProcess, 1);
            (void)::WaitForSingleObject(Process.hProcess, 5000);
            ::CloseHandle(Process.hThread);
            ::CloseHandle(Process.hProcess);
            return 45;
        }
        return 42;
#endif
    }
} // namespace

#if defined(UE_LPAC_RAW_ENTRY)
extern "C" [[noreturn]] void WINAPI FixtureEntry()
{
    ::ExitProcess(static_cast<UINT>(FixtureMain()));
}
#else
int main()
{
    return FixtureMain();
}
#endif
