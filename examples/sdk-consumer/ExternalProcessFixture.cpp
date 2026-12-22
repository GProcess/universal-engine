// Independent trusted program; no Universal Engine headers or linkage.
#include <cstdint>
#include <cstdlib>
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

    int Run(const std::vector<std::string>& args)
    {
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
