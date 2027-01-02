#include "../development/src/ToolAdmission.hpp"

#include <cstdlib>
#include <iostream>
#include <type_traits>

namespace
{
    using namespace ue::development::detail;
    using namespace std::chrono_literals;
    using ue::execution::MonotonicClock;

    static_assert(!std::is_copy_constructible_v<PreparedToolRequest>);
    static_assert(std::is_nothrow_move_constructible_v<PreparedToolRequest>);

    struct SFixture
    {
        bool Trusted = true;
        bool Stable = true;
        bool Workspace = true;
        bool Authorized = true;
        bool RevokeOnInspection = false;
        bool FailInspection = false;
        bool ChangeIdentity = false;
        bool ChangeDigest = false;
        unsigned Inspections = 0;
        unsigned LaunchChecks = 0;
    };

    bool Trust(void* context, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return static_cast<SFixture*>(context)->Trusted;
    }
    bool Environment(void* context, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return static_cast<SFixture*>(context)->Stable;
    }
    bool Workspace(void* context, const SToolRequest& request, EToolAdmissionPhase) noexcept
    {
        return static_cast<SFixture*>(context)->Workspace && request.WorkspaceIncarnation == 7;
    }
    bool Authorize(void* context, const SToolRequest& request, EToolAdmissionPhase phase) noexcept
    {
        auto& fixture = *static_cast<SFixture*>(context);
        if (phase == EToolAdmissionPhase::Launch)
            ++fixture.LaunchChecks;
        return fixture.Authorized && request.Arguments.size() == 1 &&
               request.Arguments[0].empty() && request.Environment.size() == 1 &&
               request.Environment[0].Name == "MODE" && request.Environment[0].Value == "safe" &&
               request.Effect == "build" && request.Tool.Permissions.size() == 1 &&
               request.Tool.Permissions[0] == "build.local";
    }
    ue::TResult<SExecutableEvidence> Inspect(void* context, const SToolRequest& request) noexcept
    {
        auto& fixture = *static_cast<SFixture*>(context);
        ++fixture.Inspections;
        if (fixture.RevokeOnInspection)
            fixture.Authorized = false;
        if (fixture.FailInspection)
            return std::unexpected(std::make_error_code(std::errc::io_error));
        auto observed = request.Tool.Expected;
        if (fixture.ChangeIdentity)
            ++observed.Identity[1];
        if (fixture.ChangeDigest)
            observed.Digest[0] ^= std::byte{1};
        return observed;
    }

    SToolRequest Request()
    {
        SToolRequest request;
        request.Tool.Id = "tool.fixture";
#if defined(_WIN32)
        request.Tool.Executable = L"C:\\tool.exe";
        request.WorkingDirectory = L"C:\\work";
#else
        request.Tool.Executable = "/tool";
        request.WorkingDirectory = "/work";
#endif
        request.Tool.Version = "fixture-version";
        request.Tool.Provenance = "host-record";
        request.Tool.Expected = {{1, 2, 0}, {}, 12};
        request.Tool.Permissions = {"build.local"};
        request.Arguments = {""};
        request.Environment = {{"MODE", "safe"}};
        request.WorkspaceIncarnation = 7;
        request.Effect = "build";
        request.Deadline = MonotonicClock::now() + 1h;
        request.CleanupWait = 1s;
        request.ProcessLimit = 2;
        request.Stdout = {2, 3};
        return request;
    }

    bool Check(bool value, const char* message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }
} // namespace

int main()
{
    SFixture fixture;
    const SToolAdmissionPolicy policy{&fixture, Trust, Environment, Workspace, Authorize, Inspect};
    bool ok = Check(!PreparedToolRequest::Prepare(Request(), {}), "missing policy denied");
    auto missing = policy;
    missing.Inspect = nullptr;
    ok &= Check(!PreparedToolRequest::Prepare(Request(), missing) && fixture.Inspections == 0,
                "missing inspector denied");
    fixture.Trusted = false;
    ok &= Check(!PreparedToolRequest::Prepare(Request(), policy) && fixture.Inspections == 0,
                "no inspection before trust");
    fixture = {};
    auto request = Request();
    auto prepared = PreparedToolRequest::Prepare(request, policy);
    if (!prepared)
        return EXIT_FAILURE;
    request.Environment[0].Value = "changed";
    auto moved = std::move(*prepared);
    ok &= Check(!prepared->HasValue() && moved.HasValue(), "move transfers snapshot");
    auto admitted = moved.ConsumeForLaunch(policy);
    ok &= Check(admitted && (*admitted)->Environment[0].Value == "safe" && !moved.HasValue() &&
                    !moved.ConsumeForLaunch(policy) && fixture.Inspections == 2 &&
                    fixture.LaunchChecks == 2,
                "immutable owned input, fresh inspection and single consumption");
    const auto refusal = [&](auto change, const char* name)
    {
        fixture = {};
        auto value = PreparedToolRequest::Prepare(Request(), policy);
        if (!value)
            return false;
        change(fixture);
        const auto denied = value->ConsumeForLaunch(policy);
        return Check(!denied && !value->HasValue() && !value->ConsumeForLaunch(policy), name);
    };
    ok &= refusal([](SFixture& f) { f.ChangeDigest = true; }, "changed digest");
    ok &= refusal([](SFixture& f) { f.ChangeIdentity = true; }, "changed native identity");
    ok &= refusal([](SFixture& f) { f.Workspace = false; }, "stale workspace");
    ok &= refusal([](SFixture& f) { f.Stable = false; }, "lost stable environment");
    ok &= refusal([](SFixture& f) { f.Authorized = false; }, "revoked authority");
    ok &= refusal([](SFixture& f) { f.RevokeOnInspection = true; }, "revoked during inspection");
    ok &= refusal([](SFixture& f) { f.FailInspection = true; }, "inspection failure");
    fixture = {};
    request = Request();
    request.Deadline = MonotonicClock::now();
    const auto expired = PreparedToolRequest::Prepare(std::move(request), policy);
    ok &= Check(!expired && expired.error() == std::errc::timed_out, "expired execution deadline");
    request = Request();
    request.ProcessLimit = 0;
    ok &= Check(!PreparedToolRequest::Prepare(std::move(request), policy), "zero process limit");
    request = Request();
    request.CleanupWait = {};
    ok &= Check(!PreparedToolRequest::Prepare(std::move(request), policy), "zero cleanup budget");
    request = Request();
    request.Stdout = {3, 2};
    ok &= Check(!PreparedToolRequest::Prepare(std::move(request), policy), "invalid output budget");
    request = Request();
    request.WorkspaceIncarnation = 0;
    ok &= Check(!PreparedToolRequest::Prepare(std::move(request), policy), "absent workspace ID");
    request = Request();
    request.Tool.Id = "unqualified";
    ok &= Check(!PreparedToolRequest::Prepare(std::move(request), policy), "unqualified tool ID");
    request = Request();
    request.Tool.Provenance.clear();
    ok &= Check(!PreparedToolRequest::Prepare(std::move(request), policy), "missing provenance");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
