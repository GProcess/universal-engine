#include "../development/src/LinuxToolCgroup.hpp"
#include "NativeSha256.hpp"
#include <ue/development/Tool.hpp>

#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

#include <algorithm>
#include <climits>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <linux/landlock.h>
#include <optional>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <thread>

namespace
{
    using namespace ue::development;
    using namespace std::chrono_literals;
    namespace fs = std::filesystem;
    namespace cg = ue::development::detail::linux_cgroup;
    using Clock = ue::execution::MonotonicClock;
    using Identity = std::array<std::uint64_t, 2>;

    // cgroup.procs is a list, not an atomic single-PID receipt. Empty or
    // multiple records are inconclusive; malformed records remain failures.
    ue::TResult<std::optional<int>> SingleLeader(std::string_view text) noexcept
    {
        std::optional<int> leader;
        bool ambiguous = false;
        while (!text.empty())
        {
            const auto end = text.find('\n');
            if (end == text.npos)
                return std::unexpected(cg::Invalid());
            const auto value = cg::Number(text.substr(0, end));
            if (!value || *value == 0 || *value > static_cast<std::uint64_t>(INT_MAX))
                return std::unexpected(cg::Invalid());
            if (leader)
                ambiguous = true;
            else
                leader = static_cast<int>(*value);
            text.remove_prefix(end + 1);
        }
        return ambiguous ? std::optional<int>{} : leader;
    }

    bool MembershipControls() noexcept
    {
        const auto matches = [](std::string_view text, std::optional<int> expected)
        {
            const auto result = SingleLeader(text);
            return result && *result == expected;
        };
        return matches("", {}) && matches("42\n", 42) && matches("42\n42\n", {}) &&
               matches("42\n43\n", {}) && !SingleLeader("0\n") && !SingleLeader("42") &&
               !SingleLeader("42\n43\nx\n") && !SingleLeader("99999999999999999999\n");
    }

    struct Fixture
    {
        fs::path Root;
        WorkspaceRoots Roots;
        Fixture()
        {
            auto path = (fs::canonical(fs::temp_directory_path()) / "ue-tool-XXXXXX").string();
            if (!::mkdtemp(path.data()))
                throw std::runtime_error("temporary directory");
            Root = path;
        }
        ~Fixture()
        {
            std::error_code error;
            fs::remove_all(Root, error);
        }
        void Initialize()
        {
            Roots = {Root / "source", Root / "work", Root / "output"};
            for (const auto& path : Roots)
            {
                fs::create_directory(path);
                fs::permissions(path, fs::perms::owner_all);
            }
        }
    };

    bool Attest(void* context, const Identity& expected) noexcept
    {
        // Only the explicit host invocation supplies the prequalified identity.
        const auto& leaf = *static_cast<const SLinuxToolProvision*>(context);
        struct stat info{};
        return expected == leaf.Identity && ::lstat(leaf.Path.c_str(), &info) == 0 &&
               S_ISDIR(info.st_mode) && info.st_dev == expected[0] && info.st_ino == expected[1];
    }

    bool Allow(void*, const SToolRequest& request, EToolAdmissionPhase) noexcept
    {
        return request.Tool.Id == "fixture.linux" && request.Effect == "native-test";
    }

    // Hosted qualification only. The supervisor already owns its CLOEXEC
    // termination descriptor at final admission. Restrict the launching
    // thread before clone so the tool and every descendant inherit denial
    // of new file writes, including cgroup controls reached through aliases.
    struct LaunchPolicy
    {
        const fs::path& Leaf;
        bool Restricted = false;
    };

    bool Authorize(void* raw, const SToolRequest& request, EToolAdmissionPhase phase) noexcept
    {
        if (!Allow(nullptr, request, phase))
            return false;
        if (!raw || phase == EToolAdmissionPhase::Preparation)
            return true;
        auto& policy = *static_cast<LaunchPolicy*>(raw);
        if (policy.Restricted)
            return true;
        if (::getuid() == 0 || ::geteuid() != ::getuid() ||
            ::prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) != 1)
            return false;
        const cg::Fd dir{
            ::open(policy.Leaf.c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
        if (!dir.Valid())
            return false;
        const auto control = [&](const char* name, bool denied)
        {
            const cg::Fd fd{::openat(dir.Get(), name, O_WRONLY | O_CLOEXEC | O_NOFOLLOW)};
            return denied ? !fd.Valid() && errno == EACCES : fd.Valid();
        };
        if (!control("cgroup.kill", false) || !control("cgroup.procs", false))
            return false;
        struct landlock_ruleset_attr rules{};
        rules.handled_access_fs = LANDLOCK_ACCESS_FS_WRITE_FILE;
        const cg::Fd restriction{
            static_cast<int>(::syscall(SYS_landlock_create_ruleset, &rules, sizeof(rules), 0U))};
        if (!restriction.Valid() ||
            ::syscall(SYS_landlock_restrict_self, restriction.Get(), 0U) != 0 ||
            !control("cgroup.kill", true) || !control("cgroup.procs", true))
            return false;
        policy.Restricted = true;
        return true;
    }

    bool Identify(SToolDescriptor& tool)
    {
        struct stat info{};
        if (::lstat(tool.Executable.c_str(), &info) != 0 || !S_ISREG(info.st_mode) ||
            info.st_size <= 0)
            return false;
        tool.Expected.Identity = {info.st_dev, info.st_ino, 0};
        tool.Expected.Size = static_cast<std::uint64_t>(info.st_size);
        auto hash = ue::product_detail::NativeSha256Hasher::Create();
        std::ifstream stream(tool.Executable, std::ios::binary);
        if (!hash || !stream)
            return false;
        std::array<char, 4096> bytes{};
        do
        {
            stream.read(bytes.data(), bytes.size());
            if (!hash->Update(std::as_bytes(
                    std::span(bytes).first(static_cast<std::size_t>(stream.gcount())))))
                return false;
        } while (stream);
        const auto digest = hash->Finish();
        if (!stream.eof() || stream.bad() || !digest)
            return false;
        tool.Expected.Digest = *digest;
        return true;
    }

    // The fixture owns the orphan after the root exits. A readable pidfd
    // proves exit, not reaping. Collect only this descendant, never the root.
    bool ReapDescendant(int descriptor) noexcept
    {
        pollfd check{descriptor, POLLIN, 0};
        if (::poll(&check, 1, 2000) != 1 || (check.revents & POLLIN) == 0)
            return false;
        siginfo_t info{};
        return ::waitid(P_PIDFD, static_cast<id_t>(descriptor), &info, WEXITED | WNOHANG) == 0 &&
               info.si_pid > 0 && info.si_code == CLD_KILLED && info.si_status == SIGKILL;
    }

    struct Host
    {
        Workspace& Owner;
        SLinuxToolProvision& Leaf;
        SToolRequest Request;
        ToolRecovery Recovery;
        bool Hosted;

        // A Landlock domain cannot be relaxed. Use one joined thread per
        // operation. Thread setup stays outside both measurement scopes.
        template <typename Work> bool RunCase(Work work)
        {
            if (!Hosted)
                return work();
            bool passed = false;
            std::thread worker(
                [&]
                {
                    try
                    {
                        passed = work();
                    }
                    catch (const std::exception&)
                    {
                        passed = false;
                    }
                });
            worker.join();
            return passed;
        }

        ue::TResult<ToolOperation> Start(std::string_view mode, Clock::duration budget = 10s)
        {
            Request.Arguments.front() = mode;
            Request.Deadline = Clock::now() + budget;
            LaunchPolicy launch{Leaf.Path};
            const SToolPolicy policy{Hosted ? &launch : nullptr, Allow, Allow, Authorize};
            auto prepared = PreparedTool::Prepare(Request, Owner, policy);
            if (!prepared)
                return std::unexpected(prepared.error());
            auto operation = Recovery.Start(std::move(*prepared), Owner, policy, &Leaf);
            if (Hosted && !operation)
                std::cerr << "Native start refused, error=" << operation.error().value()
                          << " restricted=" << launch.Restricted << '\n';
            return operation;
        }

        bool Empty() const
        {
            if (Recovery.Occupied() || !Attest(&Leaf, Leaf.Identity))
                return false;
            const cg::Fd dir{
                ::open(Leaf.Path.c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
            if (!dir.Valid())
                return false;
            // A dying task can remain charged briefly after the populated transition.
            const auto deadline = Clock::now() + 2s;
            do
            {
                const auto tasks = cg::Read(dir.Get(), "pids.current");
                const auto leaders = cg::Read(dir.Get(), "cgroup.procs");
                const auto events = cg::Read(dir.Get(), "cgroup.events");
                if (!tasks || !leaders || !events)
                    return false;
                if (tasks->View() == "0\n" && leaders->View().empty() &&
                    cg::Field(events->View(), "populated") == 0U)
                    return true;
                (void)::poll(nullptr, 0, 1);
            } while (Clock::now() < deadline);
            return false;
        }

        ue::TResult<SToolResult> Finish(ToolOperation& operation, int descendant = -1)
        {
            const auto waited = operation.WaitUntil(Clock::now() + 12s);
            if (waited != EToolWaitOutcome::Ready)
            {
                (void)operation.RequestStop();
                const auto end = Clock::now() + 5s;
                while (Clock::now() < end)
                {
                    const auto state = operation.Poll();
                    if (state && state->ReadyToCollect)
                    {
                        (void)operation.Collect();
                        break;
                    }
                    (void)::poll(nullptr, 0, 1);
                }
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            }
            const auto state = operation.Snapshot();
            auto result = operation.Collect();
            const bool secondRefused = result && !operation.Collect();
            const bool reaped = descendant < 0 || ReapDescendant(descendant);
            const bool empty = result && Empty();
            if (!state || !state->RootExited || !state->TreeEmpty || !state->ReadyToCollect ||
                !result || result->CleanupExpired || result->NativeStatusIncomplete ||
                result->ObservationError || result->StopError || result->Stdout.Incomplete ||
                result->Stderr.Incomplete || !result->MayHaveRun || !secondRefused || !reaped ||
                !empty)
            {
                std::cerr << "Collection failed, error=" << (result ? 0 : result.error().value())
                          << " observation=" << (state ? state->ObservationError.value() : 0)
                          << " stop=" << (state ? state->StopError.value() : 0)
                          << " root=" << (state && state->RootExited)
                          << " tree=" << (state && state->TreeEmpty)
                          << " ready=" << (state && state->ReadyToCollect)
                          << " exit=" << (result ? result->ExitCode.value_or(256U) : 256U)
                          << " signal=" << (result ? result->Signal.value_or(0) : 0)
                          << " launch=" << (result ? result->LaunchError.value() : 0)
                          << " cause=" << (result ? static_cast<int>(result->StopCause) : -1)
                          << " cleanup_expired=" << (result && result->CleanupExpired)
                          << " status_incomplete=" << (result && result->NativeStatusIncomplete)
                          << " stdout_incomplete=" << (result && result->Stdout.Incomplete)
                          << " stderr_incomplete=" << (result && result->Stderr.Incomplete)
                          << " may_have_run=" << (result && result->MayHaveRun)
                          << " descendant_settled=" << reaped << " second_refused=" << secondRefused
                          << " empty_leaf=" << empty << '\n';
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }
            return result;
        }
    };

    bool Sample(Host& host)
    {
        auto operation = host.Start("sample");
        if (!operation)
            return false;
        const auto result = host.Finish(*operation);
        constexpr std::array out{std::byte{'a'}, std::byte{0}, std::byte{'b'}};
        constexpr std::array err{std::byte{'x'}, std::byte{0}, std::byte{'y'}};
        return result && result->ExitCode == 17U && !result->Signal && !result->LaunchError &&
               result->StopCause == EToolStopCause::None && result->Stdout.Observed == 3 &&
               result->Stderr.Observed == 3 && !result->Stdout.Truncated &&
               !result->Stderr.Truncated && std::ranges::equal(result->Stdout.Retained, out) &&
               std::ranges::equal(result->Stderr.Retained, err);
    }

#if !defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
    bool Tree(Host& host, EToolStopCause cause)
    {
        std::optional<cg::Fd> descendant;
        bool observed = false;
        const auto settled = [&](ToolOperation& active)
        {
            const auto result = host.Finish(active, descendant ? descendant->Get() : -1);
            if (result && !result->LaunchError && result->ExitCode == 23U &&
                result->StopCause == cause)
                return true;
            if (result)
                std::cerr << "Tree receipt exit=" << result->ExitCode.value_or(256U)
                          << " signal=" << result->Signal.value_or(0)
                          << " launch=" << result->LaunchError.value()
                          << " cause=" << static_cast<int>(result->StopCause) << '\n';
            return false;
        };
        bool collected = false;
        {
            auto operation = host.Start("tree", cause == EToolStopCause::Deadline ? 3s : 10s);
            if (!operation)
                return false;
            const auto deadline = Clock::now() + 2s;
            while (Clock::now() < deadline)
            {
                const auto state = operation->Poll();
                if (!state)
                {
                    std::cerr << "Tree poll error=" << state.error().value() << '\n';
                    break;
                }
                if (state->ReadyToCollect || state->LaunchError || state->ObservationError ||
                    state->StopError || state->StopCause != EToolStopCause::None)
                {
                    std::cerr << "Tree ended before live observation, root=" << state->RootExited
                              << " tree=" << state->TreeEmpty << " ready=" << state->ReadyToCollect
                              << " launch=" << state->LaunchError.value()
                              << " observation=" << state->ObservationError.value()
                              << " stop=" << state->StopError.value()
                              << " cause=" << static_cast<int>(state->StopCause) << '\n';
                    break;
                }
                if (state->RootExited && !state->TreeEmpty)
                {
                    // Reaping and membership are separate native observations.
                    // Retry only inconclusive snapshots, not the operation.
                    const cg::Fd dir{::open(host.Leaf.Path.c_str(),
                                            O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
                    const auto leaders = cg::Read(dir.Get(), "cgroup.procs");
                    if (!leaders)
                    {
                        std::cerr << "Membership read error=" << leaders.error().value() << '\n';
                        break;
                    }
                    const auto pid = SingleLeader(leaders->View());
                    if (!pid)
                    {
                        std::cerr << "Malformed membership observation\n";
                        break;
                    }
                    if (*pid)
                    {
                        cg::Fd candidate{static_cast<int>(::syscall(SYS_pidfd_open, **pid, 0U))};
                        if (!candidate.Valid())
                        {
                            const int error = errno;
                            if (error != ESRCH && error != EINTR)
                            {
                                std::cerr << "Descendant pin error=" << error << '\n';
                                break;
                            }
                        }
                        else
                        {
                            const auto confirmed = cg::Read(dir.Get(), "cgroup.procs");
                            const auto same = confirmed ? SingleLeader(confirmed->View())
                                                        : ue::TResult<std::optional<int>>{
                                                              std::unexpected(confirmed.error())};
                            if (!same)
                            {
                                std::cerr
                                    << "Membership confirmation error=" << same.error().value()
                                    << '\n';
                                break;
                            }
                            pollfd check{candidate.Get(), POLLIN, 0};
                            const int ready = ::poll(&check, 1, 0);
                            if (ready < 0 && errno != EINTR)
                            {
                                std::cerr << "Descendant poll error=" << errno << '\n';
                                break;
                            }
                            if (*same && **same == **pid && ready == 0)
                            {
                                descendant.emplace(std::move(candidate));
                                observed =
                                    !operation->Collect() && operation->WaitUntil(Clock::now()) ==
                                                                 EToolWaitOutcome::WaitTimeout;
                                break;
                            }
                        }
                    }
                }
                (void)::poll(nullptr, 0, 1);
            }
            if (!observed)
                std::cerr << "Live descendant not confirmed, pinned=" << descendant.has_value()
                          << '\n';
            if (!observed || cause == EToolStopCause::Requested)
            {
                const auto first = operation->RequestStop();
                const auto second = operation->RequestStop();
                observed = observed && first && second;
            }
            if (cause != EToolStopCause::Abandoned)
                collected = settled(*operation);
        }
        if (cause == EToolStopCause::Abandoned)
        {
            observed = observed && host.Recovery.HasPendingRecovery();
            auto recovered = host.Recovery.Recover();
            if (!recovered)
                return false;
            collected = settled(*recovered);
        }
        return observed && descendant && collected;
    }

    bool Overflow(Host& host)
    {
        host.Request.Stdout = {0, 131072};
        host.Request.Stderr = {4, 524288};
        auto operation = host.Start("output");
        if (!operation)
            return false;
        const auto result = host.Finish(*operation);
        return result && result->StopCause == EToolStopCause::OutputLimit && !result->LaunchError &&
               result->Stdout.Observed > host.Request.Stdout.Observe && result->Stdout.Truncated &&
               result->Stdout.Retained.empty() && result->Stderr.Observed >= 131072 &&
               result->Stderr.Truncated && result->Stderr.Retained.size() == 4;
    }

    bool ExecFailure(Host& host)
    {
        // Valid evidence, but no execute bit. execve must report EACCES
        // through the setup pipe after successful native creation.
        auto& tool = host.Request.Tool;
        tool.Executable = host.Request.WorkingDirectory / "non-executable";
        std::ofstream(tool.Executable) << "fixture";
        fs::permissions(tool.Executable, fs::perms::owner_read);
        if (!Identify(tool))
            return false;
        auto operation = host.Start("sample");
        if (!operation)
            return false;
        const auto result = host.Finish(*operation);
        if (!result)
            return false;
        if (result->LaunchError == std::errc::permission_denied &&
            result->StopCause == EToolStopCause::Failure && result->Stdout.Observed == 0 &&
            result->Stderr.Observed == 0)
            return true;
        std::cerr << "Exec refusal error=" << result->LaunchError.value()
                  << " cause=" << static_cast<int>(result->StopCause) << '\n';
        return false;
    }

#endif
    auto DescriptorCount()
    {
        return std::ranges::distance(fs::directory_iterator("/proc/self/fd"));
    }

    bool Measure(Host& host)
    {
        if (!host.RunCase([&] { return Sample(host); }))
            return false;
        const auto before = DescriptorCount();
        constexpr unsigned count = 8;
#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        for (unsigned index = 0; index < count; ++index)
            if (!host.RunCase(
                    [&]
                    {
                        const ue::benchmarks::AllocationScope scope{stats};
                        return Sample(host);
                    }))
                return false;
        if (!stats.Allocations || stats.Allocations != stats.Deallocations)
            return false;
        std::cout << "cpp_allocations=" << stats.Allocations
                  << " requested_bytes=" << stats.RequestedBytes
                  << " deallocations=" << stats.Deallocations;
#else
        std::array<double, count> samples{};
        for (auto& sample : samples)
        {
            if (!host.RunCase(
                    [&]
                    {
                        const auto start = Clock::now();
                        const bool ok = Sample(host);
                        sample =
                            std::chrono::duration<double, std::micro>(Clock::now() - start).count();
                        return ok;
                    }))
                return false;
        }
        std::sort(samples.begin(), samples.end());
        std::cout << "min/median/max_us=" << samples.front() << '/'
                  << (samples[3] + samples[4]) / 2.0 << '/' << samples.back();
#endif
        const auto after = DescriptorCount();
        std::cout << " operations=" << count << " descriptors=" << before << '/' << after << '\n';
        return before > 0 && before == after;
    }

    bool Run(int argc, char** argv)
    {
        const bool controls = argc == 2 && std::string_view(argv[1]) == "--controls";
#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        const bool hosted = argc == 5 && std::string_view(argv[1]) == "--hosted-leaf";
#else
        const bool hosted = argc == 20 && std::string_view(argv[1]) == "--hosted-leaves";
#endif
        const bool qualified = argc == 5 && std::string_view(argv[1]) == "--qualified-leaf";
        if (!controls && ((!hosted && !qualified) || ::geteuid() == 0))
            return false;

        if (!MembershipControls())
            return false;
        Fixture fixture;
        fixture.Initialize();
        SLinuxToolProvision leaf;
        leaf.Context = &leaf;
        leaf.Attest = Attest;
        const auto selectLeaf = [&](int offset)
        {
            if (offset < 2 || offset + 2 >= argc)
                return false;
            leaf.Path = argv[offset];
            const auto device = cg::Number(argv[offset + 1]);
            const auto inode = cg::Number(argv[offset + 2]);
            if (!device || !inode || !leaf.Path.native().starts_with("/sys/fs/cgroup/") ||
                fs::canonical(leaf.Path) != leaf.Path || leaf.Path.filename().empty())
                return false;
            leaf.Identity = {*device, *inode};
            return Attest(&leaf, leaf.Identity);
        };
        if (controls)
        {
            // A real directory with the correct identity is still not a cgroup.
            leaf.Path = fixture.Root;
            struct stat info{};
            if (::stat(leaf.Path.c_str(), &info) != 0)
                return false;
            leaf.Identity = {info.st_dev, info.st_ino};
        }
        else if (!selectLeaf(2))
            return false;
        auto project = ParseProject(
            R"({"schema":1,"id":"fixture.linux","version":"1.0.0","inputs":[],"outputs":[]})");
        if (!project)
            return false;
        const SWorkspacePolicy policy{
            &fixture, [](void* raw, std::uint64_t id, const WorkspaceRoots& roots) noexcept
            { return id != 0 && roots == static_cast<Fixture*>(raw)->Roots; },
            [](void*, const SWorkspaceRequest&) noexcept { return false; }};
        auto workspace = Workspace::Open(std::move(*project), fixture.Roots, policy);
        if (!workspace)
            return false;
        Host host{*workspace, leaf, {}, {}, hosted};
        auto& request = host.Request;
        request.Tool.Id = "fixture.linux";
        request.Tool.Executable =
            fs::canonical("/proc/self/exe").parent_path() / "ue_linux_tool_child";
        request.Tool.Version = "fixture";
        request.Tool.Provenance = "trusted-test-build";
        if (!Identify(request.Tool))
            return false;
        request.WorkingDirectory = fixture.Roots[1];
        request.WorkspaceIncarnation = workspace->Incarnation();
        request.Effect = "native-test";
        request.ProcessLimit = 2;
        request.CleanupWait = 3s;
        request.Stdout = {8, 4096};
        request.Stderr = {8, 4096};
        request.Arguments = {"sample", leaf.Path.string(), "", "a b"};
        request.Environment = {{"UE_FIXTURE", "1"}};

        if (controls)
        {
            if (!Attest(&leaf, leaf.Identity))
                return false;
            const auto refused = host.Start("sample");
            if (refused || refused.error() != std::errc::operation_not_permitted ||
                host.Recovery.Occupied())
                return false;
            leaf.Identity[1] ^= 1U;
            const auto stale = host.Start("sample");
            if (Attest(&leaf, leaf.Identity) || stale ||
                stale.error() != std::errc::operation_not_permitted || host.Recovery.Occupied())
                return false;
            std::cout << "Linux precreation controls passed. No delegated execution tested.\n";
            return true;
        }

        const auto check = [](bool ok, const char* stage)
        {
            if (!ok)
                std::cerr << "Failed Linux qualification stage: " << stage << '\n';
            return ok;
        };
        if (!check(host.Empty(), "initial leaf") || !check(Measure(host), "paired workload"))
            return false;
#if !defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        // Keep the same workspace and recovery owner. The hosted provision
        // supplies a distinct, pre-attested leaf for every destructive case.
        std::array<Identity, 6> used{leaf.Identity};
        std::size_t next = 1;
        const auto run = [&](auto work)
        {
            if (hosted)
            {
                if (host.Recovery.Occupied() || next >= used.size() ||
                    !selectLeaf(2 + 3 * static_cast<int>(next)) ||
                    std::ranges::find(used, leaf.Identity) != used.end() || !host.Empty())
                    return false;
                used[next++] = leaf.Identity;
                request.Arguments[1] = leaf.Path.string();
            }
            return host.RunCase(work);
        };
        // Adopt each orphan and verify termination independently by pidfd.
        if (!check(::prctl(PR_SET_CHILD_SUBREAPER, 1UL, 0UL, 0UL, 0UL) == 0, "subreaper") ||
            !check(run([&] { return Tree(host, EToolStopCause::Requested); }), "requested stop") ||
            !check(run([&] { return Tree(host, EToolStopCause::Deadline); }),
                   "execution deadline") ||
            !check(run([&] { return Tree(host, EToolStopCause::Abandoned); }), "host recovery") ||
            !check(run([&] { return Overflow(host); }), "output budget") ||
            !check(run([&] { return ExecFailure(host); }), "exec refusal"))
            return false;
        if (hosted && next != used.size())
            return false;
        std::cout << "Linux tree, denial probes, recovery, output and exec failure passed.\n";
#endif
        return check(host.Empty(), "final leaf");
    }
} // namespace

int main(int argc, char** argv)
{
    try
    {
        if (Run(argc, argv))
            return EXIT_SUCCESS;
    }
    catch (const std::exception&)
    {
    }
    std::cerr
        << "Linux tool qualification failed. Check host prerequisites and fixture evidence.\n";
    return EXIT_FAILURE;
}
