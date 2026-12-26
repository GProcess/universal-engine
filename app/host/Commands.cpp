#include "Commands.hpp"

#include <algorithm>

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
    constexpr NativeStringView Inspect = L"inspect";
    constexpr NativeStringView Metadata = L"--metadata";
    constexpr NativeStringView List = L"list";
    constexpr NativeStringView Activate = L"activate";
    constexpr NativeStringView Profile = L"--profile";
#else
    constexpr NativeStringView Help = "--help";
    constexpr NativeStringView Version = "--version";
    constexpr NativeStringView Check = "check";
    constexpr NativeStringView Config = "--config";
    constexpr NativeStringView Inspect = "inspect";
    constexpr NativeStringView Metadata = "--metadata";
    constexpr NativeStringView List = "list";
    constexpr NativeStringView Activate = "activate";
    constexpr NativeStringView Profile = "--profile";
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
                       "  universal-engine-host check [--config PATH]\n"
                       "  universal-engine-host inspect --metadata PATH\n"
                       "  universal-engine-host list [--config PATH]\n"
                       "  universal-engine-host activate --profile ID [--config PATH]\n",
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

    bool Print(std::string_view text)
    {
        return std::fwrite(text.data(), 1, text.size(), stdout) == text.size();
    }

    bool PrintOffer(std::string_view id, ue::SVersion version, std::string_view kind,
                    std::string_view origin, std::string_view contract,
                    ue::SVersion contractVersion)
    {
        return Print(id) &&
               std::printf(" %u.%u.%u ", version.Major, version.Minor, version.Patch) >= 0 &&
               Print(kind) && Print(" from ") && Print(origin) && Print(" contract ") &&
               Print(contract) &&
               std::printf(" %u.%u.%u\n", contractVersion.Major, contractVersion.Minor,
                           contractVersion.Patch) >= 0;
    }

    int InspectFile(const std::filesystem::path& path)
    {
        const auto bytes = ue::host::ReadDocument(path, ue::extension::MaxDependencyMetadataBytes);
        if (!bytes)
            return Fail("Error: metadata refused.\n");
        const auto metadata = ue::extension::DiscoverExtension(*bytes);
        if (!metadata)
            return Fail("Error: metadata refused.\n");
        const auto v = metadata->Version();
        if (!Print("Declared: ") || !Print(metadata->Id().Text()) ||
            std::printf(" %u.%u.%u schema=%u abi=%zu dependencies=%zu (unverified)\n", v.Major,
                        v.Minor, v.Patch, metadata->Schema(), metadata->AbiVersions().size(),
                        metadata->Dependencies().size()) < 0)
            return Fail("Error: output failed.\n");
        return Finish();
    }

    int ListOffers(std::span<const ue::host::SProfile> profiles, std::size_t limit)
    {
        if (!ue::host::FitsInventory(profiles, limit))
            return Fail("Error: inventory refused.\n");
        if (profiles.empty() && !Print("No declared profiles.\n"))
            return Fail("Error: output failed.\n");
        for (const auto& profile : profiles)
        {
            if (!Print("Declared profile: ") || !Print(profile.Id.Text()) || !Print("\n"))
                return Fail("Error: output failed.\n");
            for (const auto& module : profile.Modules)
                for (const auto& offer : module.Offers)
                {
                    const auto& contract = offer.Contract.Signature().Descriptor();
                    if (!PrintOffer(offer.Id.Text(), offer.Version, offer.Kind.Text(),
                                    module.Declaration.Id().Text(), contract.Id().Text(),
                                    contract.Version()))
                        return Fail("Error: output failed.\n");
                }
        }
        return Finish();
    }

    bool ShowActive(ue::host::Discovery& discovery, void*)
    {
        const auto entries = discovery.Snapshot();
        if (!Print("Active contributions:\n"))
            return false;
        for (const auto& entry : entries)
            if (!PrintOffer(entry.Id, entry.Version, entry.Kind, entry.Origin, entry.Contract,
                            entry.ContractVersion))
                return false;
        return true;
    }

    int ActivateProfile(ue::host::Environment& environment, NativeStringView name,
                        std::span<const ue::host::SProfile> profiles)
    {
        const ue::host::SProfile* selected = nullptr;
        if (profiles.size() > ue::extension::MaxDependencyCandidates)
            return Fail("Error: inventory refused.\n");
        for (const auto& profile : profiles)
        {
            if (!std::ranges::equal(name, profile.Id.Text()))
                continue;
            if (selected)
                return Fail("Error: ambiguous profile.\n");
            selected = &profile;
        }
        if (!selected)
            return Fail("Error: profile unavailable.\n");

        const auto report = ue::host::Discovery::Run(environment, *selected, ShowActive, nullptr);
        if (report.Failure != ue::host::EDiscoveryError::None || report.Cleanup)
        {
            if (report.Failure != ue::host::EDiscoveryError::None)
                std::fputs("Error: profile operation failed.\n", stderr);
            if (report.NativeCodeMayHaveRun)
                std::fputs("Native code may have run.\n", stderr);
            if (report.Cleanup || report.UnconfirmedActivationCleanup)
                std::fputs("Error: cleanup unconfirmed.\n", stderr);
            return EXIT_FAILURE;
        }
        if (std::printf("Optional dependencies omitted: %zu\nInstances released: %zu, modules "
                        "retained: %zu\n",
                        report.OptionalOmissions, report.ReleasedInstances,
                        report.RetainedModules) < 0)
            return Fail("Error: output failed.\n");
        return Finish();
    }
} // namespace

namespace ue::host
{
    int RunHost(int argc, NativeChar* argv[], std::span<const SProfile> profiles) noexcept
    {
        try
        {
            if (argc <= 1)
                return PrintHelp();
            const NativeStringView command{argv[1]};
            if (argc == 2 && command == Help)
                return PrintHelp();
            if (argc == 2 && command == Version)
                return PrintVersion();
            if (command == Inspect && argc == 4 && NativeStringView{argv[2]} == Metadata)
                return InspectFile(argv[3]);

            const bool activate = command == Activate;
            const int next = activate ? 4 : 2;
            if ((command != Check && command != List && !activate) ||
                (activate && (argc < 4 || NativeStringView{argv[2]} != Profile ||
                              NativeStringView{argv[3]}.empty())) ||
                (argc != next && (argc != next + 2 || NativeStringView{argv[next]} != Config)))
                return Fail("Error: invalid arguments.\n");

            Configuration configuration;
            if (argc != next)
            {
                const auto parsed = ReadConfiguration(argv[next + 1]);
                if (!parsed)
                    return Fail("Error: configuration refused.\n");
                configuration = *parsed;
            }
            if (command == List)
                return ListOffers(profiles, configuration.MaxContributions());
            Environment environment{configuration};
            if (!environment.Start() || !environment.CheckContributionCapacity(0))
                return Fail("Error: host assembly failed.\n");
            const int result =
                activate ? ActivateProfile(environment, argv[3], profiles) : EXIT_SUCCESS;
            if (!environment.Stop())
                return Fail("Error: host shutdown failed.\n");
            if (activate)
                return result;
            if (!Print("Host check: OK\n"))
                return Fail("Error: output failed.\n");
            return Finish();
        }
        catch (...)
        {
            return Fail("Error: host operation failed.\n");
        }
    }
} // namespace ue::host
