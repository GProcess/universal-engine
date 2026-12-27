#include "Commands.hpp"

#include <algorithm>

#include <ue/Version.hpp>

#include <array>
#include <cinttypes>
#include <cstdio>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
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
    constexpr NativeStringView Invoke = L"invoke";
    constexpr NativeStringView Request = L"--request";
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
    constexpr NativeStringView Invoke = "invoke";
    constexpr NativeStringView Request = "--request";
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
        if (std::fputs(
                "Usage:\n"
                "  universal-engine-host --help\n"
                "  universal-engine-host --version\n"
                "  universal-engine-host check [--config PATH]\n"
                "  universal-engine-host inspect --metadata PATH\n"
                "  universal-engine-host list [--config PATH]\n"
                "  universal-engine-host activate --profile ID [--config PATH]\n"
                "  universal-engine-host invoke --profile ID --request PATH [--config PATH]\n",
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

    using namespace ue::host;

    std::expected<const SProfile*, ECode> SelectProfile(NativeStringView name,
                                                        std::span<const SProfile> profiles)
    {
        if (profiles.size() > ue::extension::MaxDependencyCandidates)
            return std::unexpected(ECode::LimitExceeded);
        const SProfile* selected = nullptr;
        for (const auto& profile : profiles)
        {
            if (!std::ranges::equal(name, profile.Id.Text()))
                continue;
            if (selected)
                return std::unexpected(ECode::Ambiguous);
            selected = &profile;
        }
        if (!selected)
            return std::unexpected(ECode::NotFound);
        return selected;
    }

    ECode DocumentError(std::error_code error, ECode fallback)
    {
        return error == std::errc::file_too_large || error == std::errc::not_enough_memory
                   ? ECode::LimitExceeded
                   : fallback;
    }

    SOutcome InvokeCommand(int argc, NativeChar* argv[], std::span<const SProfile> profiles)
    {
        const auto start = Clock::now();
        if ((argc != 6 && argc != 8) || NativeStringView{argv[2]} != Profile || !*argv[3] ||
            NativeStringView{argv[4]} != Request || !*argv[5] ||
            (argc == 8 && (NativeStringView{argv[6]} != Config || !*argv[7])))
            return {ECode::InvalidArguments, EPhase::Command};

        const auto bytes = ReadDocument(argv[5], MaximumDocumentBytes);
        if (!bytes)
            return {DocumentError(bytes.error(), ECode::IoError), EPhase::Request};
        const auto request = ParseRequest(*bytes);
        if (!request)
            return {DocumentError(request.error(), ECode::InvalidRequest), EPhase::Request};

        const auto budget = std::chrono::milliseconds{request->TimeoutMs};
        if (start > Clock::time_point::max() - budget)
            return {ECode::LimitExceeded, EPhase::Request};
        const SDeadline deadline{start + budget};
        SOutcome result{ECode::Ok, EPhase::Complete};
        if (!result.CheckDeadline(deadline, EPhase::Request))
            return result;
        Configuration config;
        if (argc == 8)
        {
            const auto file = ReadDocument(argv[7], MaximumDocumentBytes);
            if (!file)
                result.Fail(DocumentError(file.error(), ECode::IoError), EPhase::Config);
            else
            {
                const auto parsed = ParseConfiguration(*file);
                if (!parsed)
                    result.Fail(DocumentError(parsed.error(), ECode::InvalidConfig),
                                EPhase::Config);
                else
                    config = *parsed;
            }
            if (!result.CheckDeadline(deadline, EPhase::Config) || result.Code != ECode::Ok)
                return result;
        }
        const auto selected = SelectProfile(argv[3], profiles);
        if (!selected)
            return {selected.error(), EPhase::Selection};
        Environment environment{config};
        if (!environment.Start())
            return {ECode::InternalError, EPhase::Activation};
        result = InvokeRequest(environment, **selected, *request, deadline);
        if (!environment.Stop())
        {
            result.Cleanup = ECleanup::Unconfirmed;
            result.Fail(ECode::CleanupFailed, EPhase::Cleanup);
        }
        return result;
    }

    // Only closed vocabulary and a validated decimal scalar can reach stdout.
    // Keep an allocation-independent error path even when parsing failed.
    int WriteOutcome(const SOutcome& result) noexcept
    {
        constexpr std::array codes{"ok",
                                   "invalid_arguments",
                                   "invalid_config",
                                   "invalid_request",
                                   "not_found",
                                   "ambiguous",
                                   "incompatible",
                                   "denied",
                                   "limit_exceeded",
                                   "deadline_exceeded",
                                   "activation_failed",
                                   "invocation_failed",
                                   "invalid_output",
                                   "cleanup_failed",
                                   "io_error",
                                   "internal_error"};
        constexpr std::array phases{"command",    "config",    "request",   "selection",
                                    "activation", "admission", "execution", "validation",
                                    "cleanup",    "complete"};
        constexpr std::array effects{"none", "entered", "completed", "unknown"};
        constexpr std::array cleanups{"not_needed", "complete", "unconfirmed"};
        static_assert(codes.size() == static_cast<std::size_t>(ECode::InternalError) + 1);
        static_assert(phases.size() == static_cast<std::size_t>(EPhase::Complete) + 1);
        static_assert(effects.size() == static_cast<std::size_t>(EEffect::Unknown) + 1);
        static_assert(cleanups.size() == static_cast<std::size_t>(ECleanup::Unconfirmed) + 1);
        const auto boolean = [](bool value) { return value ? "true" : "false"; };
        const bool ok = result.Code == ECode::Ok && result.Output.has_value();
        char output[96] = "null";
        if (ok)
        {
            const int size = std::snprintf(
                output, sizeof output, R"({"output":{"type":"uint64","value":"%)" PRIu64 R"("}})",
                *result.Output);
            if (size < 0 || static_cast<std::size_t>(size) >= sizeof output)
                return EXIT_FAILURE;
        }
        char record[512];
        static_assert(sizeof record <= 4096);
        const int length = std::snprintf(
            record, sizeof record,
            R"({"schema":1,"ok":%s,"code":"%s","phase":"%s","deadline_expired":%s,)"
            R"("native_code_may_have_run":%s,"producer_called":%s,"managed_effect":"%s",)"
            R"("cleanup":"%s","outputs":%s})"
            "\n",
            boolean(ok), codes[static_cast<std::size_t>(result.Code)],
            phases[static_cast<std::size_t>(result.Phase)], boolean(result.DeadlineExpired),
            boolean(result.NativeCodeMayHaveRun), boolean(result.ProducerCalled),
            effects[static_cast<std::size_t>(result.ManagedEffect)],
            cleanups[static_cast<std::size_t>(result.Cleanup)], output);
        if (length <= 0 || static_cast<std::size_t>(length) >= sizeof record)
            return EXIT_FAILURE;
#ifdef _WIN32
        if (_setmode(_fileno(stdout), _O_BINARY) == -1)
            return EXIT_FAILURE;
#endif
        const auto size = static_cast<std::size_t>(length);
        const bool written = std::fwrite(record, 1, size, stdout) == size;
        const bool flushed = std::fflush(stdout) == 0 && !std::ferror(stdout);
        return written && flushed && ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    int ActivateProfile(Environment& environment, NativeStringView name,
                        std::span<const SProfile> profiles)
    {
        const auto selection = SelectProfile(name, profiles);
        if (!selection)
        {
            if (selection.error() == ECode::LimitExceeded)
                return Fail("Error: inventory refused.\n");
            if (selection.error() == ECode::Ambiguous)
                return Fail("Error: ambiguous profile.\n");
            return Fail("Error: profile unavailable.\n");
        }
        const auto* selected = *selection;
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
            if (command == Invoke)
            {
                try
                {
                    return WriteOutcome(InvokeCommand(argc, argv, profiles));
                }
                catch (const std::bad_alloc&)
                {
                    return WriteOutcome({ECode::LimitExceeded, EPhase::Command});
                }
                catch (...)
                {
                    return WriteOutcome({ECode::InternalError, EPhase::Command});
                }
            }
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
