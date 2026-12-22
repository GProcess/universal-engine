// Independent trusted program; no Universal Engine headers or linkage.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
    std::filesystem::path Path(std::string_view value)
    {
        std::u8string bytes;
        bytes.reserve(value.size());
        for (const char c : value)
            bytes.push_back(static_cast<char8_t>(static_cast<unsigned char>(c)));
        return std::filesystem::path(bytes);
    }

#if defined(_WIN32)
    std::string Utf8(std::wstring_view value)
    {
        if (value.empty())
            return {};
        const int length =
            ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                  static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
        if (!length)
            std::abort();
        std::string result(static_cast<std::size_t>(length), '\0');
        if (::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                  static_cast<int>(value.size()), result.data(), length, nullptr,
                                  nullptr) != length)
            std::abort();
        return result;
    }
#endif

    // Independent wire fixture: no UE headers, no codec or transport reuse.
    // Read exactly the fixed golden frame and return those bytes.
    int Echo(std::string_view token, std::string_view sentinel = {})
    {
        const auto numeric = std::stoull(std::string{token});
#if defined(_WIN32)
        if (!sentinel.empty())
        {
            const auto value = static_cast<std::uintptr_t>(std::stoull(std::string{sentinel}));
            // The parent verifies its own event remains unsignalled.
            (void)::SetEvent(reinterpret_cast<HANDLE>(value));
        }
        if (::GetFileType(::GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_CHAR ||
            ::GetFileType(::GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_CHAR ||
            ::GetFileType(::GetStdHandle(STD_ERROR_HANDLE)) != FILE_TYPE_CHAR)
            return 76;
        const auto endpoint = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(numeric));
        if (!::SetHandleInformation(endpoint, HANDLE_FLAG_INHERIT, 0))
            return 71;
        const HANDLE event = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!event)
            return 72;
#else
        if (!sentinel.empty() &&
            (::fcntl(std::stoi(std::string{sentinel}), F_GETFD) != -1 || errno != EBADF))
            return 76;
        struct stat nullDevice{};
        if (::stat("/dev/null", &nullDevice) != 0)
            return 76;
        for (int fd = 0; fd < 3; ++fd)
        {
            struct stat actual{};
            if (::fstat(fd, &actual) != 0 || actual.st_dev != nullDevice.st_dev ||
                actual.st_ino != nullDevice.st_ino)
                return 76;
        }
        if (numeric != 3 || ::fcntl(3, F_SETFD, FD_CLOEXEC) != 0)
            return 71;
        constexpr int endpoint = 3;
#endif
        std::array<unsigned char, 47> frame{};
        constexpr char expected[] = "\x55\x45\x42\x46\x00\x01\x00\x00\x00\x00\x00\x23\x00\x03\x00"
                                    "\x03\x00\x00\x00\x01\x00\x00\x00\x02\x00\x00\x00\x03\x00\x00"
                                    "\x00\x04\x00\x00\x00\x05\x00\x00\x00\x06\x78\x2e\x79\x7a\x2e"
                                    "\x77\x05";
        static_assert(sizeof(expected) - 1 == 47);
        int exitCode = 42;
        for (const bool write : {false, true})
        {
            if (write && std::memcmp(frame.data(), expected, frame.size()) != 0)
            {
                exitCode = 73;
                break;
            }
            std::size_t offset = 0;
            while (offset < frame.size())
            {
#if defined(_WIN32)
                OVERLAPPED operation{};
                operation.hEvent = event;
                (void)::ResetEvent(event);
                DWORD transferred = 0;
                const auto count = static_cast<DWORD>(frame.size() - offset);
                const BOOL ok = write ? ::WriteFile(endpoint, frame.data() + offset, count,
                                                    &transferred, &operation)
                                      : ::ReadFile(endpoint, frame.data() + offset, count,
                                                   &transferred, &operation);
                if (!ok && (::GetLastError() != ERROR_IO_PENDING ||
                            !::GetOverlappedResult(endpoint, &operation, &transferred, TRUE)))
                {
                    exitCode = 74;
                    break;
                }
#else
                const auto transferred =
                    write ? ::send(endpoint, frame.data() + offset, frame.size() - offset,
                                   MSG_NOSIGNAL)
                          : ::recv(endpoint, frame.data() + offset, frame.size() - offset, 0);
                if (transferred < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
                {
                    pollfd ready{endpoint, static_cast<short>(write ? POLLOUT : POLLIN), 0};
                    if (::poll(&ready, 1, 15000) > 0)
                        continue;
                    exitCode = 74;
                    break;
                }
#endif
                if (transferred == 0
#if !defined(_WIN32)
                    || transferred < 0
#endif
                )
                {
                    exitCode = 75;
                    break;
                }
                offset += static_cast<std::size_t>(transferred);
            }
            if (exitCode != 42)
                break;
        }
#if defined(_WIN32)
        (void)::CloseHandle(event);
        (void)::CloseHandle(endpoint);
#else
        (void)::close(endpoint);
#endif
        return exitCode;
    }

    int Run(const std::vector<std::string>& args)
    {
        if (args.size() == 3 && args[1] == "--ipc-echo")
            return Echo(args[2]);
        if (args.size() == 4 && args[1] == "--ipc-echo")
            return Echo(args[3], args[2]);
        if (args.size() == 4 && args[1] == "--ipc-touch")
        {
#if defined(_WIN32)
            const auto token = static_cast<std::uintptr_t>(std::stoull(args[3]));
            const auto endpoint = reinterpret_cast<HANDLE>(token);
            if (::GetFileType(endpoint) != FILE_TYPE_PIPE ||
                !::SetHandleInformation(endpoint, HANDLE_FLAG_INHERIT, 0))
                return 77;
            (void)::CloseHandle(endpoint);
#else
            if (args[3] != "3" || ::fcntl(3, F_SETFD, FD_CLOEXEC) != 0)
                return 77;
            (void)::close(3);
#endif
            std::ofstream output{Path(args[2])};
            output << "started";
            output.close();
            return output ? 42 : 91;
        }
        if (args.size() == 2 && args[1] == "--exit")
            return 42;
        if (args.size() == 2 && args[1] == "--hold")
        {
#if defined(_WIN32)
            ::Sleep(INFINITE);
#else
            for (;;)
                ::pause();
#endif
            return 99;
        }
        if (args.size() == 3 && args[1] == "--touch")
        {
            std::ofstream output{Path(args[2])};
            output << "started";
            output.close();
            return output ? 42 : 91;
        }
        if (args.size() != 8 || args[1] != "--probe" || !args[2].empty() ||
            args[3] != "space and \"quote\" \\" || args[4] != "Unicode \xc3\xa9 \xf0\x9f\x8c\x8d" ||
            args[5] != "\\\"\\")
            return 92;
        if (!std::filesystem::equivalent(std::filesystem::current_path(), Path(args[6])))
            return 93;
#if defined(_WIN32)
        wchar_t value[64]{};
        if (::GetEnvironmentVariableW(L"UE_PROC_VALUE", value, 64) == 0 ||
            Utf8(value) != "explicit \xc3\xa9")
            return 94;
        if (::GetEnvironmentVariableW(L"UE_PROC_PARENT_ONLY", value, 64) != 0 ||
            ::GetLastError() != ERROR_ENVVAR_NOT_FOUND)
            return 95;
        const auto sentinel =
            reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(std::stoull(args[7])));
        // Only this test's known inheritable event may be signalled.
        // If a numeric value was recycled locally, the parent's event
        // still cannot become signalled without actual inheritance.
        if (::SetEvent(sentinel))
            return 96;
        if (::GetFileType(::GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_CHAR ||
            ::GetFileType(::GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_CHAR ||
            ::GetFileType(::GetStdHandle(STD_ERROR_HANDLE)) != FILE_TYPE_CHAR)
            return 97;
#else
        const char* value = std::getenv("UE_PROC_VALUE");
        if (!value || std::string_view{value} != "explicit \xc3\xa9")
            return 94;
        if (std::getenv("UE_PROC_PARENT_ONLY"))
            return 95;
        if (::fcntl(std::stoi(args[7]), F_GETFD) != -1 || errno != EBADF)
            return 96;
#endif
        if (std::cin.get() != std::char_traits<char>::eof())
            return 98;
        std::cout << "discarded output" << std::flush;
        std::cerr << "discarded error" << std::flush;
        return std::cout && std::cerr ? 42 : 99;
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
{
    std::vector<std::string> arguments;
    for (int i = 0; i < argc; ++i)
        arguments.push_back(Utf8(argv[i]));
    return Run(arguments);
}
#else
int main(int argc, char** argv)
{
    return Run(std::vector<std::string>(argv, argv + argc));
}
#endif
