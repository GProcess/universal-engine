#include "Commands.hpp"

#include "BoundedRun.hpp"
#include "Checkpoint.hpp"
#include "CompositionNative.hpp"
#include "Foreground.hpp"
#include "LocalControl.hpp"
#include "Service.hpp"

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
#include <memory>
#include <new>
#include <string_view>

namespace
{
    using NativeChar = std::filesystem::path::value_type;
    using NativeStringView = std::basic_string_view<NativeChar>;

#ifdef _WIN32
    constexpr NativeStringView Help = L"--help";
    constexpr NativeStringView Version = L"--version";
    constexpr NativeStringView Check = L"check";
    constexpr NativeStringView Checkpoint = L"checkpoint";
    constexpr NativeStringView Initialize = L"initialize";
    constexpr NativeStringView Resume = L"resume";
    constexpr NativeStringView Foreground = L"foreground";
    constexpr NativeStringView Service = L"service";
    constexpr NativeStringView LocalServer = L"local-control";
    constexpr NativeStringView LocalClient = L"local-request";
    constexpr NativeStringView Config = L"--config";
    constexpr NativeStringView Inspect = L"inspect";
    constexpr NativeStringView Metadata = L"--metadata";
    constexpr NativeStringView List = L"list";
    constexpr NativeStringView Activate = L"activate";
    constexpr NativeStringView Invoke = L"invoke";
    constexpr NativeStringView Validate = L"validate";
    constexpr NativeStringView Compose = L"compose";
    constexpr NativeStringView Plan = L"--plan";
    constexpr NativeStringView Request = L"--request";
    constexpr NativeStringView Profile = L"--profile";
    constexpr NativeStringView OutcomeSchema = L"--outcome-schema";
    constexpr NativeStringView Two = L"2";
    constexpr NativeStringView Three = L"3";
#else
    constexpr NativeStringView Help = "--help";
    constexpr NativeStringView Version = "--version";
    constexpr NativeStringView Check = "check";
    constexpr NativeStringView Checkpoint = "checkpoint";
    constexpr NativeStringView Initialize = "initialize";
    constexpr NativeStringView Resume = "resume";
    constexpr NativeStringView Foreground = "foreground";
    constexpr NativeStringView Service = "service";
    constexpr NativeStringView LocalServer = "local-control";
    constexpr NativeStringView LocalClient = "local-request";
    constexpr NativeStringView Config = "--config";
    constexpr NativeStringView Inspect = "inspect";
    constexpr NativeStringView Metadata = "--metadata";
    constexpr NativeStringView List = "list";
    constexpr NativeStringView Activate = "activate";
    constexpr NativeStringView Invoke = "invoke";
    constexpr NativeStringView Validate = "validate";
    constexpr NativeStringView Compose = "compose";
    constexpr NativeStringView Plan = "--plan";
    constexpr NativeStringView Request = "--request";
    constexpr NativeStringView Profile = "--profile";
    constexpr NativeStringView OutcomeSchema = "--outcome-schema";
    constexpr NativeStringView Two = "2";
    constexpr NativeStringView Three = "3";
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

    int CheckpointCommand(int argc, NativeChar* argv[])
    {
        using namespace ue::host;
        constexpr auto invalid = "Error: invalid arguments.\n";
        if (argc != 4 && argc != 5)
            return Fail(invalid);
        const NativeStringView operation{argv[2]};
        ECheckpointAction action{};
        std::uint32_t expected = 0;
        if (operation == Resume && argc == 5)
        {
            action = ECheckpointAction::Resume;
            const NativeStringView number{argv[4]};
            if (number.empty() || number.front() == '0')
                return Fail(invalid);
            for (const auto digit : number)
            {
                if (digit < '0' || digit > '9')
                    return Fail(invalid);
                expected = expected * 10 + static_cast<std::uint32_t>(digit - '0');
                if (expected > CheckCount + 1)
                    return Fail(invalid);
            }
        }
        else if (argc == 4 && (operation == Initialize || operation == Inspect))
            action = operation == Initialize ? ECheckpointAction::Initialize
                                             : ECheckpointAction::Inspect;
        else
            return Fail(invalid);

        const auto result = RunCheckpoint(action, argv[3], expected);
        if (!result)
            return Fail(
                result.error() == ECheckpointError::Unconfirmed
                    ? "Error: checkpoint replacement unconfirmed. Inspect before resuming.\n"
                    : "Error: checkpoint refused.\n");
        if (std::printf("Checkpoint schema=%" PRIu32 " next=%" PRIu32 " total=%" PRIu32
                        " generation=%" PRIu32 "\n",
                        result->Schema, result->Next, CheckCount, result->Generation) < 0)
            return Fail("Error: output failed.\n");
        return Finish();
    }

    int PrintHelp()
    {
        if (std::fputs("Usage:\n"
                       "  universal-engine-host --help\n"
                       "  universal-engine-host --version\n"
                       "  universal-engine-host check [--config PATH]\n"
                       "  universal-engine-host foreground [--config PATH]\n"
                       "  universal-engine-host service [--config PATH]\n"
                       "  universal-engine-host checkpoint initialize|inspect DIR\n"
                       "  universal-engine-host checkpoint resume DIR GENERATION\n"
                       "  universal-engine-host local-control ENDPOINT\n"
                       "  universal-engine-host local-request ENDPOINT\n"
                       "  universal-engine-host inspect --metadata PATH\n"
                       "  universal-engine-host list [--config PATH]\n"
                       "  universal-engine-host activate --profile ID [--config PATH]\n"
                       "  universal-engine-host invoke --profile ID --request PATH [--config PATH] "
                       "[--outcome-schema 2|3]\n"
                       "  universal-engine-host validate --profile ID --plan PATH [--config PATH]\n"
                       "  universal-engine-host compose --profile ID --plan PATH --request PATH "
                       "[--config PATH] [--outcome-schema 2|3]\n",
                       stdout) == EOF)
        {
            return Fail("Error: output failed.\n");
        }

        return Finish();
    }

    // Only the explicit foreground mode consumes standard input. Commands
    // are short ASCII lines; no producer, arbitrary path or authority input.
    int RunForeground(ue::host::Configuration configuration)
    {
        using namespace ue::host;
#ifdef _WIN32
        if (_setmode(_fileno(stdin), _O_BINARY) == -1)
            return Fail("Error: input mode failed.\n");
#endif
        ForegroundHost owner{configuration};
        if (!owner.Start())
            return Fail("Error: host assembly failed.\n");
        if (std::fputs("Host foreground: ready\n", stdout) == EOF || std::fflush(stdout) != 0 ||
            std::ferror(stdout) != 0)
        {
            static_cast<void>(owner.RequestDrain());
            return Fail("Error: output failed.\n");
        }

        for (;;)
        {
            std::array<char, 6> line{};
            std::size_t length = 0;
            int character = std::fgetc(stdin);
            while (character != EOF && character != '\n' && length < line.size())
            {
                line[length++] = static_cast<char>(character);
                character = std::fgetc(stdin);
            }
            if (character == EOF && std::ferror(stdin) == 0 && length == 0)
                break;
            if (character != '\n')
            {
                static_cast<void>(owner.RequestDrain());
                return Fail("Error: foreground input refused.\n");
            }
            if (length != 0 && line[length - 1] == '\r')
                --length;
            const std::string_view command{line.data(), length};
            if (command == "drain")
                break;
            if (command == "stop")
            {
                static_cast<void>(owner.RequestStop());
                break;
            }
            if (command != "check")
            {
                static_cast<void>(owner.RequestDrain());
                return Fail("Error: foreground input refused.\n");
            }
            if (owner.Submit() != EForegroundWork::Completed)
            {
                static_cast<void>(owner.RequestDrain());
                return Fail("Error: host assembly failed.\n");
            }
            if (std::fputs("Host check: OK\n", stdout) == EOF || std::fflush(stdout) != 0 ||
                std::ferror(stdout) != 0)
            {
                static_cast<void>(owner.RequestDrain());
                return Fail("Error: output failed.\n");
            }
        }
        if (!owner.RequestDrain() || owner.Snapshot().State != EForegroundState::Stopped)
            return Fail("Error: host shutdown failed.\n");
        if (std::fputs("Host foreground: stopped\n", stdout) == EOF)
            return Fail("Error: output failed.\n");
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

    bool PrintAssociation(ue::interop::SExpectedValue value)
    {
        return Print(value.SemanticId) &&
               std::printf(" %u.%u.%u ", value.SemanticVersion.Major, value.SemanticVersion.Minor,
                           value.SemanticVersion.Patch) >= 0 &&
               Print(ue::interop::detail::RepresentationId(value.Representation)) &&
               std::printf(" %u.%u.%u", value.RepresentationVersion.Major,
                           value.RepresentationVersion.Minor,
                           value.RepresentationVersion.Patch) >= 0;
    }

    int ListOffers(std::span<const ue::host::SProfile> profiles,
                   std::span<const ue::host::SBoundedProfile> bounded, std::size_t limit)
    {
        if (!ue::host::FitsInventory(profiles, limit))
            return Fail("Error: inventory refused.\n");
        for (const auto& profile : profiles)
        {
            for (const auto& module : profile.Modules)
                limit -= module.Offers.size();
            for (const auto& external : profile.External)
                limit -= external.Offers.size();
        }
        if (!ue::host::FitsBoundedInventory(bounded, limit))
            return Fail("Error: inventory refused.\n");
        if (profiles.empty() && bounded.empty() && !Print("No declared profiles.\n"))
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
            for (const auto& source : profile.External)
                for (const auto& offer : source.Offers)
                {
                    const auto& contract = offer.Contract.Signature().Descriptor();
                    if (!PrintOffer(offer.Id.Text(), offer.Version, offer.Kind.Text(),
                                    source.Origin.Text(), contract.Id().Text(), contract.Version()))
                        return Fail("Error: output failed.\n");
                }
        }
        for (const auto& profile : bounded)
        {
            if (!Print("Declared bounded profile: ") || !Print(profile.Id) || !Print("\n"))
                return Fail("Error: output failed.\n");
            for (const auto& member : profile.Members)
                for (const auto& offer : member.Offers)
                {
                    const auto& id = offer.Identity;
                    if (!Print("  route ") || !Print(ue::host::RouteName(member.Route)) ||
                        !Print(" ") ||
                        !PrintOffer(id.Id, id.Version, id.Kind, member.Origin, id.Contract,
                                    id.ContractVersion) ||
                        !Print("    input ") || !PrintAssociation(offer.Input) ||
                        !Print("\n    output ") || !PrintAssociation(offer.Output) || !Print("\n"))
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

    std::expected<const SBoundedProfile*, ECode>
    SelectBoundedProfile(NativeStringView name, std::span<const SBoundedProfile> profiles)
    {
        if (profiles.size() > MaximumContributions)
            return std::unexpected(ECode::LimitExceeded);
        const SBoundedProfile* selected = nullptr;
        for (const auto& profile : profiles)
        {
            if (!std::ranges::equal(name, profile.Id))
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
        return error == std::errc::file_too_large || error == std::errc::not_enough_memory ||
                       error == std::errc::value_too_large || error == std::errc::message_size
                   ? ECode::LimitExceeded
                   : fallback;
    }

    SOutcome InvokeCommand(int argc, NativeChar* argv[], std::span<const SProfile> profiles,
                           EOutcomeSchema schema)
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
        result = InvokeRequest(environment, **selected, *request, deadline, schema);
        if (!environment.Stop())
        {
            result.Cleanup = ECleanup::Unconfirmed;
            result.Fail(ECode::CleanupFailed, EPhase::Cleanup);
        }
        return result;
    }

    SCompositionOutcome CompositionCommand(int argc, NativeChar* argv[],
                                           std::span<const SProfile> profiles, bool validate,
                                           EOutcomeSchema schema)
    {
        const auto start = Clock::now();
        const int next = validate ? 6 : 8;
        SCompositionOutcome result;
        auto& status = result.Status;
        const auto refuse = [&](ECode code, EPhase phase)
        {
            status.Fail(code, phase);
            return result;
        };
        if ((argc != next && argc != next + 2) || NativeStringView{argv[2]} != Profile ||
            !*argv[3] || NativeStringView{argv[4]} != Plan || !*argv[5] ||
            (!validate && (NativeStringView{argv[6]} != Request || !*argv[7])) ||
            (argc == next + 2 && (NativeStringView{argv[next]} != Config || !*argv[next + 1])))
            return refuse(ECode::InvalidArguments, EPhase::Command);

        std::optional<SCompositionRequest> request;
        std::optional<SDeadline> deadline;
        if (!validate)
        {
            const auto bytes = ReadDocument(argv[7], MaximumDocumentBytes);
            if (!bytes)
                return refuse(DocumentError(bytes.error(), ECode::IoError), EPhase::Request);
            auto parsed = ParseCompositionRequest(*bytes);
            if (!parsed)
                return refuse(DocumentError(parsed.error(), ECode::InvalidRequest),
                              EPhase::Request);
            const auto budget = std::chrono::milliseconds{parsed->TimeoutMs};
            if (start > Clock::time_point::max() - budget)
                return refuse(ECode::LimitExceeded, EPhase::Request);
            deadline.emplace(SDeadline{start + budget});
            request.emplace(std::move(*parsed));
        }
        const auto inTime = [&](EPhase phase)
        { return !deadline || status.CheckDeadline(*deadline, phase); };
        if (!inTime(EPhase::Request))
            return result;
        const auto bytes = ReadDocument(argv[5], MaximumPlanBytes);
        if (!bytes)
            status.Fail(DocumentError(bytes.error(), ECode::IoError), EPhase::Request);
        if (!inTime(EPhase::Request) || !bytes)
            return result;
        const auto plan = ParseCompositionPlan(*bytes);
        if (!plan)
            status.Fail(DocumentError(plan.error(), ECode::InvalidRequest), EPhase::Request);
        if (!inTime(EPhase::Request) || !plan)
            return result;

        Configuration config;
        if (argc == next + 2)
        {
            const auto file = ReadDocument(argv[next + 1], MaximumDocumentBytes);
            if (!file)
                status.Fail(DocumentError(file.error(), ECode::IoError), EPhase::Config);
            else
            {
                const auto parsed = ParseConfiguration(*file);
                if (!parsed)
                    status.Fail(DocumentError(parsed.error(), ECode::InvalidConfig),
                                EPhase::Config);
                else
                    config = *parsed;
            }
            if (!inTime(EPhase::Config) || status.Code != ECode::Ok)
                return result;
        }
        const auto selected = SelectProfile(argv[3], profiles);
        if (!selected)
            status.Fail(selected.error(), EPhase::Selection);
        if (!inTime(EPhase::Selection) || !selected)
            return result;
        if (validate)
            return ValidateComposition(**selected, *plan, config.MaxContributions());

        Environment environment{config};
        if (!environment.Start())
            return refuse(ECode::InternalError, EPhase::Activation);
        result = ComposeRequest(environment, **selected, *plan, *request, *deadline, schema);
        if (!environment.Stop())
        {
            status.Cleanup = ECleanup::Unconfirmed;
            status.Fail(ECode::CleanupFailed, EPhase::Cleanup);
        }
        return result;
    }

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
    constexpr std::array phases{"command",   "config",    "request",    "selection", "activation",
                                "admission", "execution", "validation", "cleanup",   "complete"};
    constexpr std::array cleanups{"not_needed", "complete", "unconfirmed"};

    // Only closed vocabulary and a validated decimal scalar can reach stdout.
    // Keep an allocation-independent error path even when parsing failed.
    int WriteOutcome(const SOutcome& result, const SCompositionOutcome* composition = nullptr,
                     bool validate = false, EOutcomeSchema schema = EOutcomeSchema::Native) noexcept
    {
        constexpr std::array effects{"none", "entered", "completed", "unknown"};
        static_assert(codes.size() == static_cast<std::size_t>(ECode::InternalError) + 1);
        static_assert(phases.size() == static_cast<std::size_t>(EPhase::Complete) + 1);
        static_assert(effects.size() == static_cast<std::size_t>(EEffect::Unknown) + 1);
        static_assert(cleanups.size() == static_cast<std::size_t>(ECleanup::Unconfirmed) + 1);
        const auto boolean = [](bool value) { return value ? "true" : "false"; };
        const bool ok =
            result.Code == ECode::Ok &&
            (validate ? composition && composition->StructurallyValid : result.Output.has_value());
        char output[96] = "null";
        if (ok && !validate)
        {
            const int size = std::snprintf(
                output, sizeof output, R"({"output":{"type":"uint64","value":"%)" PRIu64 R"("}})",
                *result.Output);
            if (size < 0 || static_cast<std::size_t>(size) >= sizeof output)
                return EXIT_FAILURE;
        }
        char record[4096];
        const int length = std::snprintf(
            record, sizeof record,
            R"({"schema":%d,"ok":%s,"code":"%s","phase":"%s","deadline_expired":%s,)"
            R"("native_code_may_have_run":%s,"producer_called":%s,"managed_effect":"%s",)"
            R"("cleanup":"%s","outputs":%s)",
            static_cast<int>(schema), boolean(ok), codes[static_cast<std::size_t>(result.Code)],
            phases[static_cast<std::size_t>(result.Phase)], boolean(result.DeadlineExpired),
            boolean(result.NativeCodeMayHaveRun), boolean(result.ProducerCalled),
            effects[static_cast<std::size_t>(result.ManagedEffect)],
            cleanups[static_cast<std::size_t>(result.Cleanup)], output);
        if (length <= 0 || static_cast<std::size_t>(length) >= sizeof record)
            return EXIT_FAILURE;
        std::size_t used = static_cast<std::size_t>(length);
        const auto advance = [&](int count)
        {
            if (count < 0 || static_cast<std::size_t>(count) >= sizeof record - used)
                return false;
            used += static_cast<std::size_t>(count);
            return true;
        };
        const auto append = [&](std::string_view value)
        {
            if (value.size() >= sizeof record - used)
                return false;
            std::ranges::copy(value, record + used);
            used += value.size();
            return true;
        };
        if (schema == EOutcomeSchema::Transport &&
            !advance(std::snprintf(
                record + used, sizeof record - used,
                R"(,"external_code_may_have_run":%s,"external_cleanup_unconfirmed":%s,)"
                R"("external":{"not_dispatched":%zu,"confirmed_failure":%zu,)"
                R"("confirmed_success":%zu,"indeterminate":%zu})",
                boolean(result.ExternalCodeMayHaveRun), boolean(result.ExternalCleanupUnconfirmed),
                result.External.NotDispatched, result.External.ConfirmedFailure,
                result.External.ConfirmedSuccess, result.External.Indeterminate)))
            return EXIT_FAILURE;
        if (composition)
        {
            if (composition->FailurePathSize > composition->FailurePath.size() ||
                !advance(std::snprintf(
                    record + used, sizeof record - used,
                    R"(,"command":"%s","structurally_valid":%s,"completed_leaves":%zu,)"
                    R"("completed_iterations":%zu,"producer_calls":%zu,"effects_entered":%zu,)"
                    R"("effects_completed":%zu,"failure_path":[)",
                    validate ? "validate" : "compose", boolean(composition->StructurallyValid),
                    composition->CompletedLeaves, composition->CompletedIterations,
                    composition->ProducerCalls, composition->EffectsEntered,
                    composition->EffectsCompleted)))
                return EXIT_FAILURE;
            for (std::size_t index = 0; index < composition->FailurePathSize; ++index)
                if (!advance(std::snprintf(record + used, sizeof record - used, "%s%zu",
                                           index ? "," : "", composition->FailurePath[index])))
                    return EXIT_FAILURE;
            if (!append("]"))
                return EXIT_FAILURE;
        }
        if (!append("}\n"))
            return EXIT_FAILURE;
#ifdef _WIN32
        if (_setmode(_fileno(stdout), _O_BINARY) == -1)
            return EXIT_FAILURE;
#endif
        const bool written = std::fwrite(record, 1, used, stdout) == used;
        const bool flushed = std::fflush(stdout) == 0 && !std::ferror(stdout);
        return written && flushed && ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    // Serialize only closed vocabulary, counters and a validated successful
    // frame. The entire result including its LF fits the independent 16 KiB
    // capacity. Never echo user text, diagnostics or an intermediate frame.
    int WriteBoundedOutcome(SBoundedOutcome result, const char* command,
                            const SBoundedInput* value = nullptr, bool validate = false) noexcept
    {
        const auto boolean = [](bool state) { return state ? "true" : "false"; };
        bool ok = result.Code == ECode::Ok &&
                  (validate ? result.StructurallyValid
                            : result.HasOutput && value && !value->Frame().empty());
        std::array<char, 1024> refusal;
        std::unique_ptr<char[]> storage;
        std::span<char> record = refusal;
        if (ok && !validate)
        {
            storage.reset(new (std::nothrow) char[MaximumBoundedOutcomeBytes]);
            if (storage)
                record = {storage.get(), MaximumBoundedOutcomeBytes};
            else
            {
                result.Fail(ECode::LimitExceeded, EPhase::Complete);
                ok = false;
            }
        }
        char failure[32] = "null";
        if (result.FailurePosition)
        {
            const auto length =
                std::snprintf(failure, sizeof failure, "%zu", *result.FailurePosition);
            if (length <= 0 || static_cast<std::size_t>(length) >= sizeof failure)
                return EXIT_FAILURE;
        }
        const int length = std::snprintf(
            record.data(), record.size(),
            R"({"schema":3,"ok":%s,"code":"%s","phase":"%s","command":"%s",)"
            R"("structurally_valid":%s,"deadline_expired":%s,"cancelled":%s,)"
            R"("native_code_may_have_run":%s,"external_code_may_have_run":%s,)"
            R"("cleanup":"%s","native_calls":%zu,"external":{"not_dispatched":%zu,)"
            R"("confirmed_failure":%zu,"confirmed_success":%zu,"indeterminate":%zu},)"
            R"("completed_leaves":%zu,"traffic_bytes":%zu,"failure_position":%s,"outputs":)",
            boolean(ok), codes[static_cast<std::size_t>(result.Code)],
            phases[static_cast<std::size_t>(result.Phase)], command,
            boolean(result.StructurallyValid), boolean(result.DeadlineExpired),
            boolean(result.Cancelled), boolean(result.NativeCodeMayHaveRun),
            boolean(result.ExternalCodeMayHaveRun),
            cleanups[static_cast<std::size_t>(result.Cleanup)], result.NativeCalls,
            result.External.NotDispatched, result.External.ConfirmedFailure,
            result.External.ConfirmedSuccess, result.External.Indeterminate, result.Completed,
            result.TrafficBytes, failure);
        if (length <= 0 || static_cast<std::size_t>(length) >= record.size())
            return EXIT_FAILURE;
        std::size_t used = static_cast<std::size_t>(length);
        const auto append = [&](std::string_view text)
        {
            if (text.size() > record.size() - used)
                return false;
            std::ranges::copy(text, record.begin() + static_cast<std::ptrdiff_t>(used));
            used += text.size();
            return true;
        };
        if (ok && !validate)
        {
            constexpr std::string_view suffix = "\"}}}\n";
            if (!append(R"({"output":{"type":"uebf_base64","value":")") ||
                suffix.size() > record.size() - used)
                return EXIT_FAILURE;
            const auto capacity = record.size() - used - suffix.size();
            const auto encoded =
                EncodeBoundedFrameText(value->Frame(), record.subspan(used, capacity));
            if (!encoded)
                return EXIT_FAILURE;
            used += *encoded;
            if (!append(suffix))
                return EXIT_FAILURE;
        }
        else if (!append("null}\n"))
            return EXIT_FAILURE;
#ifdef _WIN32
        if (_setmode(_fileno(stdout), _O_BINARY) == -1)
            return EXIT_FAILURE;
#endif
        const bool written = std::fwrite(record.data(), 1, used, stdout) == used;
        const bool flushed = std::fflush(stdout) == 0 && !std::ferror(stdout);
        return written && flushed && ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    int BoundedRefusal(const char* command, ECode code, EPhase phase) noexcept
    {
        SBoundedOutcome result;
        result.Fail(code, phase);
        result.DeadlineExpired = code == ECode::DeadlineExceeded;
        return WriteBoundedOutcome(result, command);
    }

    template <typename Selector>
    int ExecuteBoundedCommand(const char* command, NativeStringView profileName,
                              const NativeChar* configPath,
                              std::span<const SBoundedProfile> profiles, SBoundedInput& input,
                              SDeadline deadline, const SBoundedPlan* plan, Selector select)
    {
        if (deadline.Expired())
            return BoundedRefusal(command, ECode::DeadlineExceeded, EPhase::Request);
        Configuration configuration;
        if (configPath)
        {
            const auto parsed = ReadConfiguration(configPath);
            if (!parsed)
                return BoundedRefusal(command, DocumentError(parsed.error(), ECode::InvalidConfig),
                                      EPhase::Config);
            configuration = *parsed;
        }
        if (deadline.Expired())
            return BoundedRefusal(command, ECode::DeadlineExceeded, EPhase::Config);
        const auto profile = SelectBoundedProfile(profileName, profiles);
        if (!profile)
            return BoundedRefusal(command, profile.error(), EPhase::Selection);
        const auto selected = select(**profile, configuration.MaxContributions(), deadline);
        if (!selected)
            return BoundedRefusal(command, selected.error(), EPhase::Selection);
        const auto result = RunBounded(**profile, *selected, plan, input, deadline);
        return WriteBoundedOutcome(result, command, &input);
    }

    template <bool ComposeCommand>
    int BoundedCommand(int argc, NativeChar* argv[], std::span<const SBoundedProfile> profiles)
    {
        constexpr bool compose = ComposeCommand;
        const auto start = Clock::now();
        const char* command = compose ? "compose" : "invoke";
        const int next = compose ? 8 : 6;
        if ((argc != next && argc != next + 2) || NativeStringView{argv[2]} != Profile ||
            !*argv[3] || NativeStringView{argv[4]} != (compose ? Plan : Request) || !*argv[5] ||
            (compose && (NativeStringView{argv[6]} != Request || !*argv[7])) ||
            (argc == next + 2 && (NativeStringView{argv[next]} != Config || !*argv[next + 1])))
            return BoundedRefusal(command, ECode::InvalidArguments, EPhase::Command);
        const auto bytes = ReadDocument(argv[compose ? 7 : 5], MaximumDocumentBytes);
        if (!bytes)
            return BoundedRefusal(command, DocumentError(bytes.error(), ECode::IoError),
                                  EPhase::Request);
        const auto makeDeadline = [&](std::uint32_t timeout) -> std::optional<SDeadline>
        {
            const auto budget = std::chrono::milliseconds{timeout};
            if (start > Clock::time_point::max() - budget)
                return std::nullopt;
            return SDeadline{start + budget};
        };
        const auto* config = argc == next + 2 ? argv[next + 1] : nullptr;
        if constexpr (!compose)
        {
            auto request = ParseBoundedRequest(*bytes);
            if (!request)
                return BoundedRefusal(command,
                                      DocumentError(request.error(), ECode::InvalidRequest),
                                      EPhase::Request);
            const auto deadline = makeDeadline(request->TimeoutMs);
            if (!deadline)
                return BoundedRefusal(command, ECode::LimitExceeded, EPhase::Request);
            return ExecuteBoundedCommand(
                command, argv[3], config, profiles, request->Input, *deadline, nullptr,
                [&](const SBoundedProfile& profile, std::size_t limit, SDeadline end)
                { return SelectBoundedInvocation(profile, *request, limit, &end); });
        }

        else
        {
            auto request = ParseBoundedCompositionRequest(*bytes);
            if (!request)
                return BoundedRefusal(command,
                                      DocumentError(request.error(), ECode::InvalidRequest),
                                      EPhase::Request);
            const auto deadline = makeDeadline(request->TimeoutMs);
            if (!deadline)
                return BoundedRefusal(command, ECode::LimitExceeded, EPhase::Request);
            if (deadline->Expired())
                return BoundedRefusal(command, ECode::DeadlineExceeded, EPhase::Request);
            const auto planBytes = ReadDocument(argv[5], MaximumPlanBytes);
            if (!planBytes)
                return BoundedRefusal(command, DocumentError(planBytes.error(), ECode::IoError),
                                      EPhase::Request);
            const auto plan = ParseBoundedPlan(*planBytes);
            if (!plan)
                return BoundedRefusal(command, DocumentError(plan.error(), ECode::InvalidRequest),
                                      EPhase::Request);
            if (plan->Id != request->Plan ||
                !ue::interop::detail::EqualVersion(plan->Version, request->PlanVersion))
                return BoundedRefusal(command, ECode::Incompatible, EPhase::Selection);
            return ExecuteBoundedCommand(
                command, argv[3], config, profiles, request->Input, *deadline, &*plan,
                [&](const SBoundedProfile& profile, std::size_t limit, SDeadline end)
                { return SelectBoundedPlan(profile, *plan, limit, &end); });
        }
    }

    int ValidateCommand(int argc, NativeChar* argv[], std::span<const SProfile> profiles,
                        std::span<const SBoundedProfile> bounded) noexcept
    {
        bool boundedSchema = false;
        const auto refuse = [&](ECode code, EPhase phase)
        {
            if (boundedSchema)
                return BoundedRefusal("validate", code, phase);
            SCompositionOutcome result;
            result.Status.Fail(code, phase);
            return WriteOutcome(result.Status, &result, true);
        };
        try
        {
            if ((argc != 6 && argc != 8) || NativeStringView{argv[2]} != Profile || !*argv[3] ||
                NativeStringView{argv[4]} != Plan || !*argv[5] ||
                (argc == 8 && (NativeStringView{argv[6]} != Config || !*argv[7])))
                return refuse(ECode::InvalidArguments, EPhase::Command);
            const auto bytes = ReadDocument(argv[5], MaximumPlanBytes);
            if (!bytes)
                return refuse(DocumentError(bytes.error(), ECode::IoError), EPhase::Request);
            const auto plan = ParseValidationPlan(*bytes, boundedSchema);
            if (!plan)
                return refuse(DocumentError(plan.error(), ECode::InvalidRequest), EPhase::Request);
            Configuration config;
            if (argc == 8)
            {
                const auto parsed = ReadConfiguration(argv[7]);
                if (!parsed)
                    return refuse(DocumentError(parsed.error(), ECode::InvalidConfig),
                                  EPhase::Config);
                config = *parsed;
            }
            if (boundedSchema)
            {
                const auto profile = SelectBoundedProfile(argv[3], bounded);
                if (!profile)
                    return refuse(profile.error(), EPhase::Selection);
                const auto selected = SelectBoundedPlan(**profile, std::get<SBoundedPlan>(*plan),
                                                        config.MaxContributions());
                if (!selected)
                    return refuse(selected.error(), EPhase::Selection);
                SBoundedOutcome result;
                result.StructurallyValid = true;
                return WriteBoundedOutcome(result, "validate", nullptr, true);
            }
            const auto profile = SelectProfile(argv[3], profiles);
            if (!profile)
                return refuse(profile.error(), EPhase::Selection);
            const auto result = ValidateComposition(**profile, std::get<SCompositionPlan>(*plan),
                                                    config.MaxContributions());
            return WriteOutcome(result.Status, &result, true);
        }
        catch (const std::bad_alloc&)
        {
            return refuse(ECode::LimitExceeded, EPhase::Command);
        }
        catch (...)
        {
            return refuse(ECode::InternalError, EPhase::Command);
        }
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
    int RunHost(int argc, NativeChar* argv[], std::span<const SProfile> profiles,
                std::span<const SBoundedProfile> bounded) noexcept
    {
        try
        {
            if (argc <= 1)
                return PrintHelp();
            const NativeStringView command{argv[1]};
            if (command == Checkpoint)
                return CheckpointCommand(argc, argv);
            if (command == LocalServer || command == LocalClient)
            {
                if (argc != 3 || !RunLocalControl(command == LocalServer, argv[2]))
                    return Fail("Error: local control refused.\n");
                return EXIT_SUCCESS;
            }
            if (command == Validate)
                return ValidateCommand(argc, argv, profiles, bounded);
            if ((command == Invoke || command == Compose) && argc >= 4 &&
                NativeStringView{argv[argc - 2]} == OutcomeSchema &&
                NativeStringView{argv[argc - 1]} == Three)
            {
                const char* name = command == Compose ? "compose" : "invoke";
                try
                {
                    return command == Compose ? BoundedCommand<true>(argc - 2, argv, bounded)
                                              : BoundedCommand<false>(argc - 2, argv, bounded);
                }
                catch (const std::bad_alloc&)
                {
                    return BoundedRefusal(name, ECode::LimitExceeded, EPhase::Command);
                }
                catch (...)
                {
                    return BoundedRefusal(name, ECode::InternalError, EPhase::Command);
                }
            }
            if (command == Compose)
            {
                auto schema = EOutcomeSchema::Native;
                if (command == Compose && argc >= 4 &&
                    NativeStringView{argv[argc - 2]} == OutcomeSchema &&
                    NativeStringView{argv[argc - 1]} == Two)
                {
                    schema = EOutcomeSchema::Transport;
                    argc -= 2;
                }
                SCompositionOutcome result;
                try
                {
                    result = CompositionCommand(argc, argv, profiles, command == Validate, schema);
                }
                catch (const std::bad_alloc&)
                {
                    result.Status.Fail(ECode::LimitExceeded, EPhase::Command);
                }
                catch (...)
                {
                    result.Status.Fail(ECode::InternalError, EPhase::Command);
                }
                return WriteOutcome(result.Status, &result, command == Validate, schema);
            }
            if (command == Invoke)
            {
                auto schema = EOutcomeSchema::Native;
                if (argc >= 4 && NativeStringView{argv[argc - 2]} == OutcomeSchema &&
                    NativeStringView{argv[argc - 1]} == Two)
                {
                    schema = EOutcomeSchema::Transport;
                    argc -= 2;
                }
                try
                {
                    return WriteOutcome(InvokeCommand(argc, argv, profiles, schema), nullptr, false,
                                        schema);
                }
                catch (const std::bad_alloc&)
                {
                    return WriteOutcome({ECode::LimitExceeded, EPhase::Command}, nullptr, false,
                                        schema);
                }
                catch (...)
                {
                    return WriteOutcome({ECode::InternalError, EPhase::Command}, nullptr, false,
                                        schema);
                }
            }
            if (argc == 2 && command == Help)
                return PrintHelp();
            if (argc == 2 && command == Version)
                return PrintVersion();
            if (command == Inspect && argc == 4 && NativeStringView{argv[2]} == Metadata)
                return InspectFile(argv[3]);

            if (command == Service)
            {
                if (argc != 2 && (argc != 4 || NativeStringView{argv[2]} != Config))
                    return Fail("Error: invalid arguments.\n");
                if (!profiles.empty() || !bounded.empty() ||
                    !RunNativeService(argc == 4 ? argv[3] : nullptr))
                    return Fail("Error: service refused or failed.\n");
                return EXIT_SUCCESS;
            }

            const bool activate = command == Activate;
            const int next = activate ? 4 : 2;
            if ((command != Check && command != List && command != Foreground && !activate) ||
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
                return ListOffers(profiles, bounded, configuration.MaxContributions());
            if (command == Foreground)
                return RunForeground(configuration);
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
