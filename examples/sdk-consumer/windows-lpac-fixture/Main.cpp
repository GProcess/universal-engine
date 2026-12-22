#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

int main()
{
#if defined(UE_LPAC_WAIT_FIXTURE)
    ::Sleep(INFINITE);
    return 99;
#else
    wchar_t sentinel[2]{};
    ::SetLastError(ERROR_SUCCESS);
    if (::GetEnvironmentVariableW(L"UE_LPAC_SENTINEL", sentinel, 2) != 0 ||
        ::GetLastError() != ERROR_ENVVAR_NOT_FOUND)
        return 40;

    // The host creates this file with no access granted to the package.
    const auto privateFile = ::CreateFileW(L"host-only.txt", GENERIC_READ, FILE_SHARE_READ, nullptr,
                                           OPEN_EXISTING, 0, nullptr);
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
    wchar_t image[260]{};
    const auto size = ::GetModuleFileNameW(nullptr, image, 260);
    if (!size || size >= 260)
        return 44;
    STARTUPINFOW startup{};
    startup.cb = static_cast<DWORD>(sizeof(startup));
    PROCESS_INFORMATION process{};
    if (::CreateProcessW(image, nullptr, nullptr, nullptr, FALSE,
                         CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
    {
        (void)::TerminateProcess(process.hProcess, 1);
        (void)::WaitForSingleObject(process.hProcess, 5000);
        ::CloseHandle(process.hThread);
        ::CloseHandle(process.hProcess);
        return 45;
    }
    return 42;
#endif
}
