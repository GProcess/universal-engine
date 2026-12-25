#include <ue/Version.hpp>
#include <ue/authority/FileReadAccess.hpp>

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <string_view>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace
{
    using NativeChar = std::filesystem::path::value_type;
    using NativeStringView = std::basic_string_view<NativeChar>;

#ifdef _WIN32
    constexpr NativeStringView HelpArgument = L"--help";
    constexpr NativeStringView VersionArgument = L"--version";
    constexpr NativeStringView ReadCommand = L"read";
#else
    constexpr NativeStringView HelpArgument = "--help";
    constexpr NativeStringView VersionArgument = "--version";
    constexpr NativeStringView ReadCommand = "read";
#endif

    constexpr std::size_t ReadBufferSize = 4096;

    int Fail(const char* message)
    {
        std::fputs(message, stderr);

        return EXIT_FAILURE;
    }

    int FinishOutput()
    {
        if (std::fflush(stdout) != 0 || std::ferror(stdout) != 0)
        {
            return Fail("Error: failed to write standard output.\n");
        }

        return EXIT_SUCCESS;
    }

    int PrintVersion()
    {
        const auto version = ue::GetVersionString();

        if (std::fputs("Universal Engine ", stdout) == EOF ||
            std::fwrite(version.data(), 1, version.size(), stdout) != version.size() ||
            std::fputc('\n', stdout) == EOF)
        {
            return Fail("Error: failed to write standard output.\n");
        }

        return FinishOutput();
    }

    int PrintHelp()
    {
        if (std::fputs("Usage:\n"
                       "  universal-engine\n"
                       "  universal-engine --help\n"
                       "  universal-engine --version\n"
                       "  universal-engine read <path>\n",
                       stdout) == EOF)
        {
            return Fail("Error: failed to write standard output.\n");
        }

        return FinishOutput();
    }

    bool PrepareBinaryOutput()
    {
#ifdef _WIN32
        const int descriptor = _fileno(stdout);

        return descriptor >= 0 && _setmode(descriptor, _O_BINARY) != -1;
#else
        return true;
#endif
    }

    int ReadFile(const std::filesystem::path& path)
    {
        if (path.empty())
        {
            return Fail("Error: empty file path.\n");
        }

        if (!PrepareBinaryOutput())
        {
            return Fail("Error: failed to prepare binary output.\n");
        }

        auto access = ue::authority::GrantFileRead(path);

        if (!access)
        {
            return Fail("Error: failed to acquire file read access.\n");
        }

        std::array<char, ReadBufferSize> buffer{};

        for (;;)
        {
            const auto read = access->Read(buffer);

            if (!read)
            {
                return Fail("Error: failed to read file.\n");
            }

            if (*read == 0)
            {
                break;
            }

            if (std::fwrite(buffer.data(), 1, *read, stdout) != *read)
            {
                return Fail("Error: failed to write standard output.\n");
            }
        }

        const auto closed = access->Close();

        if (!closed)
        {
            return Fail("Error: failed to close file read access.\n");
        }

        return FinishOutput();
    }

    int Run(int argc, NativeChar* argv[])
    {
        try
        {
            if (argc <= 1)
            {
                return PrintVersion();
            }

            const NativeStringView command{argv[1]};

            if (command == HelpArgument)
            {
                if (argc != 2)
                {
                    return Fail("Error: invalid arguments.\n");
                }

                return PrintHelp();
            }

            if (command == VersionArgument)
            {
                if (argc != 2)
                {
                    return Fail("Error: invalid arguments.\n");
                }

                return PrintVersion();
            }

            if (command == ReadCommand)
            {
                if (argc != 3)
                {
                    return Fail("Error: invalid arguments.\n");
                }

                return ReadFile(std::filesystem::path{argv[2]});
            }

            return Fail("Error: unknown command.\n");
        }
        catch (const std::exception&)
        {
            return Fail("Error: unexpected standard exception.\n");
        }
        catch (...)
        {
            return Fail("Error: unexpected exception.\n");
        }
    }
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[])
#else
int main(int argc, char* argv[])
#endif
{
    return Run(argc, argv);
}
