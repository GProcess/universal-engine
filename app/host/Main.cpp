#include "Configuration.hpp"
#include "Environment.hpp"

#include <ue/Version.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string_view>

namespace
{
    using NativeChar = std::filesystem::path::value_type;
    using NativeStringView = std::basic_string_view<NativeChar>;

#ifdef _WIN32
    constexpr NativeStringView Help = L"--help";
    constexpr NativeStringView Version = L"--version";
    constexpr NativeStringView Check = L"check";
    constexpr NativeStringView Config = L"--config";
#else
    constexpr NativeStringView Help = "--help";
    constexpr NativeStringView Version = "--version";
    constexpr NativeStringView Check = "check";
    constexpr NativeStringView Config = "--config";
#endif

    int Fail(const char* message)
    {
        std::fputs(message, stderr);
        return EXIT_FAILURE;
    }

    int Finish()
    {
        if (std::fflush(stdout) != 0 || std::ferror(stdout) != 0)
        {
            return Fail("Error: output failed.\n");
        }

        return EXIT_SUCCESS;
    }

    int PrintHelp()
    {
        if (std::fputs("Usage:\n"
                       "  universal-engine-host --help\n"
                       "  universal-engine-host --version\n"
                       "  universal-engine-host check [--config PATH]\n",
                       stdout) == EOF)
        {
            return Fail("Error: output failed.\n");
        }

        return Finish();
    }

    int PrintVersion()
    {
        const auto version = ue::GetVersionString();

        if (std::fputs("Universal Engine Host ", stdout) == EOF ||
            std::fwrite(version.data(), 1, version.size(), stdout) != version.size() ||
            std::fputc('\n', stdout) == EOF)
        {
            return Fail("Error: output failed.\n");
        }

        return Finish();
    }

    int Run(int argc, NativeChar* argv[])
    {
        try
        {
            if (argc <= 1 || (argc == 2 && NativeStringView{argv[1]} == Help))
            {
                return PrintHelp();
            }

            if (argc == 2 && NativeStringView{argv[1]} == Version)
            {
                return PrintVersion();
            }

            if (NativeStringView{argv[1]} != Check ||
                (argc != 2 && (argc != 4 || NativeStringView{argv[2]} != Config)))
            {
                return Fail("Error: invalid arguments.\n");
            }

            ue::host::Configuration configuration;
            if (argc == 4)
            {
                const auto parsed = ue::host::ReadConfiguration(std::filesystem::path{argv[3]});
                if (!parsed)
                {
                    return Fail("Error: configuration refused.\n");
                }

                configuration = *parsed;
            }

            ue::host::Environment environment{configuration};
            if (!environment.Start() || !environment.CheckContributionCapacity(0) ||
                !environment.Stop())
            {
                return Fail("Error: host assembly failed.\n");
            }

            if (std::fputs("Host check: OK\n", stdout) == EOF)
            {
                return Fail("Error: output failed.\n");
            }

            return Finish();
        }
        catch (...)
        {
            return Fail("Error: host operation failed.\n");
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
