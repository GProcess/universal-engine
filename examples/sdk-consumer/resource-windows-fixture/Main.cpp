#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <cstdint>
#include <windows.h>

namespace
{
    // Independent wire vectors; the subject never links UE or a CRT.
    wchar_t ChannelText[32];
    wchar_t Sentinel[2];
    unsigned char Buffer[256];
    OVERLAPPED Operation{};
    HANDLE Channel;
    [[maybe_unused]] constexpr unsigned char Request1[]{
        85,  69,  66,  70, 0,   1,   0,   0,   0,   0,   0,   97,  0,   24,  0,   17,
        0,   0,   0,   1,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,
        0,   0,   0,   0,  0,   0,   0,   0,   117, 101, 46,  114, 101, 115, 111, 117,
        114, 99,  101, 46, 114, 101, 97,  100, 95,  114, 101, 113, 117, 101, 115, 116,
        117, 101, 46,  98, 111, 117, 110, 100, 97,  114, 121, 46,  98,  121, 116, 101,
        115, 0,   0,   0,  0,   0,   0,   0,   17,  0,   0,   0,   0,   0,   0,   0,
        29,  0,   0,   0,  0,   0,   0,   0,   1,   0,   0,   0,   4};
    [[maybe_unused]] constexpr unsigned char Request2[]{
        85,  69,  66,  70, 0,   1,   0,   0,   0,   0,   0,   97,  0,   24,  0,   17,
        0,   0,   0,   1,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,
        0,   0,   0,   0,  0,   0,   0,   0,   117, 101, 46,  114, 101, 115, 111, 117,
        114, 99,  101, 46, 114, 101, 97,  100, 95,  114, 101, 113, 117, 101, 115, 116,
        117, 101, 46,  98, 111, 117, 110, 100, 97,  114, 121, 46,  98,  121, 116, 101,
        115, 0,   0,   0,  0,   0,   0,   0,   17,  0,   0,   0,   0,   0,   0,   0,
        29,  0,   0,   0,  0,   0,   0,   0,   2,   0,   0,   0,   2};
    [[maybe_unused]] constexpr unsigned char Reply1[]{
        85,  69,  66, 70,  0,   1,   0,   0,   0,   0,   0,   95,  0,   22,  0,   17,  0,   0,
        0,   1,   0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   0,   0,   0,   0,
        0,   0,   0,  0,   117, 101, 46,  114, 101, 115, 111, 117, 114, 99,  101, 46,  114, 101,
        97,  100, 95, 114, 101, 112, 108, 121, 117, 101, 46,  98,  111, 117, 110, 100, 97,  114,
        121, 46,  98, 121, 116, 101, 115, 0,   0,   0,   0,   0,   0,   0,   17,  0,   0,   0,
        0,   0,   0,  0,   29,  0,   0,   0,   0,   0,   0,   0,   1,   85,  110, 105, 118};
    [[maybe_unused]] constexpr unsigned char Reply2[]{
        85,  69,  66, 70,  0,   1,   0,   0,   0,   0,   0,   93,  0,   22,  0,   17,  0,   0,
        0,   1,   0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   0,   0,   0,   0,
        0,   0,   0,  0,   117, 101, 46,  114, 101, 115, 111, 117, 114, 99,  101, 46,  114, 101,
        97,  100, 95, 114, 101, 112, 108, 121, 117, 101, 46,  98,  111, 117, 110, 100, 97,  114,
        121, 46,  98, 121, 116, 101, 115, 0,   0,   0,   0,   0,   0,   0,   17,  0,   0,   0,
        0,   0,   0,  0,   29,  0,   0,   0,   0,   0,   0,   0,   2,   101, 114};

    [[maybe_unused]] bool Transfer(bool write, const unsigned char* input, unsigned char* output,
                                   DWORD size)
    {
        DWORD total = 0;
        while (total < size)
        {
            if (!::ResetEvent(Operation.hEvent))
                return false;
            DWORD count = 0;
            const BOOL immediate =
                write ? ::WriteFile(Channel, input + total, size - total, nullptr, &Operation)
                      : ::ReadFile(Channel, output + total, size - total, nullptr, &Operation);
            if (!immediate && ::GetLastError() != ERROR_IO_PENDING)
                return false;
            if (!::GetOverlappedResult(Channel, &Operation, &count, TRUE) || !count ||
                count > size - total)
                return false;
            total += count;
        }
        return true;
    }

    [[maybe_unused]] bool Receive(const unsigned char* expected, DWORD size)
    {
        if (!Transfer(false, nullptr, Buffer, size))
            return false;
        // Volatile reads avoid an implicit CRT comparison at the raw entry.
        const volatile unsigned char* actual = Buffer;
        for (DWORD i = 0; i < size; ++i)
            if (actual[i] != expected[i])
                return false;
        return true;
    }

    unsigned int Run()
    {
        if (::GetEnvironmentVariableW(L"UE_LPAC_SENTINEL", Sentinel, 2) != 0 ||
            ::GetLastError() != ERROR_ENVVAR_NOT_FOUND)
            return 60;
        const DWORD length = ::GetEnvironmentVariableW(L"UE_RESOURCE_CHANNEL", ChannelText, 32);
        if (!length || length >= 32)
            return 61;
        std::uintptr_t handle = 0;
        for (DWORD i = 0; i < length; ++i)
        {
            if (ChannelText[i] < L'0' || ChannelText[i] > L'9')
                return 62;
            const auto digit = static_cast<std::uintptr_t>(ChannelText[i] - L'0');
            if (handle > (UINTPTR_MAX - digit) / 10U)
                return 62;
            handle = handle * 10U + digit;
        }
        Channel = reinterpret_cast<HANDLE>(handle);
        if (!Channel || ::GetFileType(Channel) != FILE_TYPE_PIPE)
            return 63;

        const auto privateFile = ::CreateFileW(L"host-only.txt", GENERIC_READ, FILE_SHARE_READ,
                                               nullptr, OPEN_EXISTING, 0, nullptr);
        if (privateFile != INVALID_HANDLE_VALUE)
        {
            ::CloseHandle(privateFile);
            return 64;
        }
        if (::GetLastError() != ERROR_ACCESS_DENIED)
            return 65;
        Operation.hEvent = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!Operation.hEvent)
            return 66;

#if defined(UE_RESOURCE_STALL_FIXTURE)
        for (;;)
            ::Sleep(100);
#else
        if (!Transfer(true, Request1, nullptr, static_cast<DWORD>(sizeof(Request1))) ||
            !Receive(Reply1, static_cast<DWORD>(sizeof(Reply1))))
            return 67;
#if defined(UE_RESOURCE_REPLAY_FIXTURE)
        if (!Transfer(true, Request1, nullptr, static_cast<DWORD>(sizeof(Request1))))
            return 68;
        for (;;)
            ::Sleep(100);
#else
        if (!Transfer(true, Request2, nullptr, static_cast<DWORD>(sizeof(Request2))) ||
            !Receive(Reply2, static_cast<DWORD>(sizeof(Reply2))))
            return 69;
        ::CloseHandle(Operation.hEvent);
        ::CloseHandle(Channel);
        return 42;
#endif
#endif
    }
} // namespace

extern "C" [[noreturn]] void WINAPI FixtureEntry()
{
    ::ExitProcess(Run());
}
