#include "../development/src/ToolNativeAdmission.hpp"

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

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
#endif

namespace
{
    namespace fs = std::filesystem;
    using namespace ue::development;
    using namespace ue::development::detail;
    using namespace std::chrono_literals;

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
                const auto path = temp / ("ue-native-admission-" + std::to_string(random()) + "-" +
                                          std::to_string(random()));
                if (fs::create_directory(path))
                {
                    Root = path;
                    break;
                }
            }
            if (Root.empty())
                throw std::runtime_error("Cannot create isolated fixture");
            try
            {
                Roots = {Root / "source", Root / "work", Root / "output"};
                for (const auto& path : Roots)
                {
                    fs::create_directory(path);
                    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace);
                }
                fs::create_directory(Root / "outside");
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

    struct SHost
    {
        bool Stable = true;
        bool Trusted = true;
        bool Permit = true;
    };

    bool WorkspaceEnvironment(void* raw, std::uint64_t id, const WorkspaceRoots&) noexcept
    {
        return id != 0 && static_cast<const SHost*>(raw)->Stable;
    }

    bool WorkspaceAuthorize(void*, const SWorkspaceRequest&) noexcept
    {
        return false;
    }

    bool Trust(void* raw, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return static_cast<const SHost*>(raw)->Trusted;
    }

    bool Environment(void* raw, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return static_cast<const SHost*>(raw)->Stable;
    }

    bool Authorize(void* raw, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return static_cast<const SHost*>(raw)->Permit;
    }

    bool Write(const fs::path& path, const std::string& bytes)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        file.close();
        return file.good();
    }

    std::array<std::byte, 32> KnownDigest() noexcept
    {
        constexpr std::string_view hex =
            "e5c8309afda18ec4ec225ada92dab2d5768f7d845d8cebf2b9968392a6bfd6de";
        const auto digit = [](char value) { return value <= '9' ? value - '0' : value - 'a' + 10; };
        std::array<std::byte, 32> result{};
        for (std::size_t index = 0; index < result.size(); ++index)
            result[index] = static_cast<std::byte>(digit(hex[2 * index]) * 16 +
                                                   digit(hex[2 * index + 1]));
        return result;
    }

    bool ReadIdentity(const fs::path& path, std::array<std::uint64_t, 3>& result)
    {
#if defined(_WIN32)
        FILE_ID_INFO id{};
        const HANDLE file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ,
                                        nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        const BOOL known = GetFileInformationByHandleEx(file, FileIdInfo, &id, sizeof(id));
        const BOOL closed = CloseHandle(file);
        if (!known || !closed)
            return false;
        result[0] = id.VolumeSerialNumber;
        std::memcpy(result.data() + 1, id.FileId.Identifier, 16);
        return true;
#else
        struct stat id{};
        if (::lstat(path.c_str(), &id) != 0)
            return false;
        result = {static_cast<std::uint64_t>(id.st_dev), static_cast<std::uint64_t>(id.st_ino), 0};
        return true;
#endif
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
    try
    {
        SFixture fixture;
        SHost host;
        auto project = ParseProject(
            R"({"schema":1,"id":"fixture.native","version":"1.0.0","inputs":[],"outputs":[]})");
        if (!project)
            return EXIT_FAILURE;
        auto workspace = Workspace::Open(std::move(*project), fixture.Roots,
                                         {&host, WorkspaceEnvironment, WorkspaceAuthorize});
        if (!workspace)
            return EXIT_FAILURE;
        const auto path = fixture.Root / "tool.exe";
        const std::string bytes(8193, 'x');
        if (!Write(path, bytes))
            return EXIT_FAILURE;

        SToolRequest request;
        request.Tool.Id = "tool.fixture";
        request.Tool.Executable = path;
        request.Tool.Version = "fixture";
        request.Tool.Provenance = "host-record";
        request.Tool.Expected.Digest = KnownDigest();
        request.Tool.Expected.Size = bytes.size();
        if (!ReadIdentity(path, request.Tool.Expected.Identity))
            return EXIT_FAILURE;
        request.WorkingDirectory = fixture.Roots[1];
        request.WorkspaceIncarnation = workspace->Incarnation();
        request.Effect = "fixture";
        request.Deadline = ue::execution::MonotonicClock::now() + 1h;
        request.CleanupWait = 1s;
        request.ProcessLimit = 1;
        const SNativeToolPolicy policy{&host, Trust, Environment, Authorize};

        auto prepared = PrepareNativeTool(request, *workspace, policy);
        if (!prepared)
            return EXIT_FAILURE;
        auto admitted = ConsumeNativeTool(std::move(*prepared), *workspace, policy);
        bool ok = Check(admitted && (*admitted)->Tool.Expected.Digest == KnownDigest() &&
                            (*admitted)->WorkspaceIncarnation == request.WorkspaceIncarnation,
                        "concrete native preparation and fresh admission");
        ok &= Check(!prepared->HasValue(), "consumed preparation");
        ok &= Check(!PrepareNativeTool(request, *workspace, {}), "missing host policy");
        auto outside = request;
        outside.WorkingDirectory = fixture.Root / "outside";
        ok &= Check(!PrepareNativeTool(outside, *workspace, policy), "outside workspace");
        auto stale = request;
        ++stale.WorkspaceIncarnation;
        ok &= Check(!PrepareNativeTool(stale, *workspace, policy), "wrong incarnation");
        auto altered = request;
        altered.Tool.Expected.Digest[0] ^= std::byte{1};
        ok &= Check(!PrepareNativeTool(altered, *workspace, policy), "wrong digest");

        prepared = PrepareNativeTool(request, *workspace, policy);
        if (!prepared)
            return EXIT_FAILURE;
        host.Permit = false;
        ok &= Check(!ConsumeNativeTool(std::move(*prepared), *workspace, policy),
                    "live authority revoked");
        host.Permit = true;
        prepared = PrepareNativeTool(request, *workspace, policy);
        if (!prepared)
            return EXIT_FAILURE;
        host.Stable = false;
        ok &= Check(!ConsumeNativeTool(std::move(*prepared), *workspace, policy),
                    "environment revoked");
        host.Stable = true;

        prepared = PrepareNativeTool(request, *workspace, policy);
        if (!prepared || !Write(path, std::string(bytes.size(), 'y')))
            return EXIT_FAILURE;
        ok &= Check(!ConsumeNativeTool(std::move(*prepared), *workspace, policy),
                    "native digest changed");
        if (!Write(path, bytes))
            return EXIT_FAILURE;
        prepared = PrepareNativeTool(request, *workspace, policy);
        if (!prepared)
            return EXIT_FAILURE;
        auto moved = std::move(*workspace);
        ok &= Check(!ConsumeNativeTool(std::move(*prepared), *workspace, policy),
                    "moved workspace refused");
        ok &= Check(PrepareNativeTool(request, moved, policy).has_value(),
                    "same live workspace after ownership transfer");
        // No fixture is executable or launched; this exercises admission only.
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Native admission fixture error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
