#include <ue/development/Tool.hpp>

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <type_traits>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__)
#include <sys/stat.h>
#include <sys/statvfs.h>
#endif

namespace
{
    namespace fs = std::filesystem;
    using namespace ue::development;
    using namespace std::chrono_literals;
    static_assert(!std::is_copy_constructible_v<PreparedTool>);
    static_assert(std::is_nothrow_move_constructible_v<PreparedTool>);
    static_assert(!std::is_copy_constructible_v<ToolOperation>);
    static_assert(std::is_nothrow_move_constructible_v<ToolOperation>);
    static_assert(!std::is_move_constructible_v<ToolRecovery>);

    struct SFixture
    {
        fs::path Root;
        WorkspaceRoots Roots;
        SFixture()
        {
            const auto temp = fs::canonical(fs::temp_directory_path());
            std::random_device random;
            for (unsigned attempt = 0; attempt < 32; ++attempt)
            {
                const auto path = temp / ("ue-public-tool-" + std::to_string(random()) + "-" +
                                          std::to_string(random()));
                if (fs::create_directory(path))
                {
                    Root = path;
                    break;
                }
            }
            if (Root.empty())
                throw std::runtime_error("Cannot create fixture");
            try
            {
                Roots = {Root / "source", Root / "work", Root / "output"};
                for (const auto& path : Roots)
                {
                    fs::create_directory(path);
                    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace);
                }
                std::ofstream file(Root / "fixture.exe", std::ios::binary);
                file << std::string(8193, 'x');
                file.close();
                if (!file.good())
                    throw std::runtime_error("Cannot write fixture");
            }
            catch (...)
            {
                std::error_code error;
                fs::remove_all(Root, error);
                throw;
            }
        }
        ~SFixture()
        {
            std::error_code error;
            fs::remove_all(Root, error);
        }
    };

    bool Environment(void*, std::uint64_t incarnation, const WorkspaceRoots&) noexcept
    {
        return incarnation != 0;
    }
    bool WorkspaceAuthorize(void*, const SWorkspaceRequest&) noexcept
    {
        return false;
    }
    bool Allow(void*, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return true;
    }
    bool Authorize(void* raw, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return *static_cast<const bool*>(raw);
    }
    bool Check(bool result, const char* message)
    {
        if (!result)
            std::cerr << "Failed: " << message << '\n';
        return result;
    }

    bool Identity(const fs::path& path, SExecutableEvidence& evidence)
    {
#if defined(_WIN32)
        FILE_ID_INFO id{};
        const HANDLE file = ::CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ,
                                          nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        const BOOL known = ::GetFileInformationByHandleEx(file, FileIdInfo, &id, sizeof(id));
        const BOOL closed = ::CloseHandle(file);
        if (!known || !closed)
            return false;
        evidence.Identity[0] = id.VolumeSerialNumber;
        std::memcpy(evidence.Identity.data() + 1, id.FileId.Identifier, 16);
#else
        struct stat id{};
        if (::lstat(path.c_str(), &id) != 0)
            return false;
        evidence.Identity = {static_cast<std::uint64_t>(id.st_dev),
                             static_cast<std::uint64_t>(id.st_ino), 0};
#endif
        evidence.Size = fs::file_size(path);
        constexpr std::string_view hex =
            "e5c8309afda18ec4ec225ada92dab2d5768f7d845d8cebf2b9968392a6bfd6de";
        const auto digit = [](char value) { return value <= '9' ? value - '0' : value - 'a' + 10; };
        for (std::size_t index = 0; index < evidence.Digest.size(); ++index)
            evidence.Digest[index] =
                static_cast<std::byte>(digit(hex[2 * index]) * 16 + digit(hex[2 * index + 1]));
        return true;
    }
} // namespace

int main()
{
    try
    {
        SFixture fixture;
        bool permitted = true;
        const SToolPolicy policy{&permitted, Allow, Allow, Authorize};
        auto project = ParseProject(
            R"({"schema":1,"id":"fixture.public_tool","version":"1.0.0","inputs":[],"outputs":[]})");
        if (!project)
            return EXIT_FAILURE;
        auto workspace = Workspace::Open(std::move(*project), fixture.Roots,
                                         {nullptr, Environment, WorkspaceAuthorize});
        if (!workspace)
            return EXIT_FAILURE;
        ToolRecovery recovery;
        bool ok =
            Check(!recovery.Occupied() && !recovery.HasPendingRecovery() && !recovery.Recover(),
                  "empty recovery owner");
        SToolRequest request;
        request.Tool.Id = "tool.fixture";
        request.Tool.Executable = fixture.Root / "fixture.exe";
        request.Tool.Version = "fixture";
        request.Tool.Provenance = "host-record";
        if (!Identity(request.Tool.Executable, request.Tool.Expected))
            return EXIT_FAILURE;
        request.WorkingDirectory = fixture.Roots[1];
        request.WorkspaceIncarnation = workspace->Incarnation();
        request.Effect = "test-admission";
        request.Deadline = ue::execution::MonotonicClock::now() + 1h;
        request.CleanupWait = 1s;
        request.ProcessLimit = 1;
        ok &= Check(!PreparedTool::Prepare(request, *workspace, {}), "missing host policy");
        auto wrong = request;
        wrong.Tool.Expected.Digest[0] ^= std::byte{1};
        ok &= Check(!PreparedTool::Prepare(wrong, *workspace, policy), "changed digest");
        auto prepared = PreparedTool::Prepare(request, *workspace, policy);
        if (!prepared)
            return EXIT_FAILURE;
        auto moved = std::move(*prepared);
        ok &= Check(!prepared->HasValue() && moved.HasValue(), "move-only preparation");
        ok &= Check(!recovery.Start(std::move(*prepared), *workspace, policy),
                    "moved preparation refused");
#if defined(_WIN32)
        // The dummy file must not run. Revoke authority before native creation.
        permitted = false;
        const auto refused = recovery.Start(std::move(moved), *workspace, policy);
#else
        // The Linux host must explicitly provide a qualified leaf; no fallback.
        const auto refused = recovery.Start(std::move(moved), *workspace, policy);
#endif
        ok &= Check(!refused && !moved.HasValue() && !recovery.Occupied() &&
                        !recovery.HasPendingRecovery(),
                    "precreation refusal consumes preparation");
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Public tool fixture error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
