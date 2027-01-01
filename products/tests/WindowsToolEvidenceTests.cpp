#include "../development/src/WindowsToolEvidence.hpp"

#if defined(_WIN32)
#include "NativeSha256.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

namespace
{
    using namespace ue::development::detail;
    using namespace std::chrono_literals;
    namespace fs = std::filesystem;

    struct SFixture
    {
        fs::path Root;
        SFixture()
        {
            const auto temp = fs::canonical(fs::temp_directory_path());
            std::random_device random;
            for (unsigned attempt = 0; attempt < 32; ++attempt)
            {
                const auto candidate = temp / ("ue-win-tool-" + std::to_string(random()) + "-" +
                                               std::to_string(random()));
                if (fs::create_directory(candidate))
                {
                    Root = candidate;
                    break;
                }
            }
            if (Root.empty())
                throw std::runtime_error("Cannot create tool fixture");
        }
        ~SFixture()
        {
            std::error_code error;
            fs::remove_all(Root, error);
        }
    };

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

    bool Write(const fs::path& path, const std::string& bytes)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        file.close();
        return file.good();
    }

    bool Allow(void*, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return true;
    }

    ue::TResult<SExecutableEvidence> Inspect(void*, const SToolRequest& request) noexcept
    {
        try
        {
            return InspectWindowsExecutable<ue::product_detail::NativeSha256Hasher>(request);
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (const std::system_error& error)
        {
            return std::unexpected(error.code());
        }
        catch (const std::length_error&)
        {
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }
    }

    bool Check(bool result, const char* message)
    {
        if (!result)
            std::cerr << "Failed: " << message << '\n';
        return result;
    }
} // namespace

int main()
{
    try
    {
        const SFixture fixture;
        const auto path = fixture.Root / "tool.exe";
        const std::string bytes(8193, 'x');
        if (!Write(path, bytes))
            return EXIT_FAILURE;
        // Obtain the approved identity independently from the inspection helper.
        FILE_ID_INFO identity{};
        {
            const HANDLE handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ,
                                              nullptr, OPEN_EXISTING, 0, nullptr);
            if (handle == INVALID_HANDLE_VALUE)
                return EXIT_FAILURE;
            const BOOL known =
                GetFileInformationByHandleEx(handle, FileIdInfo, &identity, sizeof(identity));
            const BOOL closed = CloseHandle(handle);
            if (!known || !closed)
                return EXIT_FAILURE;
        }
        SToolRequest request;
        request.Tool.Id = "tool.fixture";
        request.Tool.Executable = path;
        request.Tool.Version = "fixture";
        request.Tool.Provenance = "host-record";
        request.Tool.Expected.Identity[0] = identity.VolumeSerialNumber;
        std::memcpy(request.Tool.Expected.Identity.data() + 1, identity.FileId.Identifier, 16);
        request.Tool.Expected.Digest = KnownDigest();
        request.Tool.Expected.Size = bytes.size();
        request.WorkingDirectory = fixture.Root;
        request.WorkspaceIncarnation = 1;
        request.Effect = "fixture";
        request.Deadline = ue::execution::MonotonicClock::now() + 1h;
        request.CleanupWait = 1s;
        request.ProcessLimit = 1;
        const SToolAdmissionPolicy policy{nullptr, Allow, Allow, Allow, Allow, Inspect};
        const auto observed = Inspect(nullptr, request);
        bool ok = Check(observed && *observed == request.Tool.Expected,
                        "native identity and known SHA-256 across three chunks");
        auto prepared = PreparedToolRequest::Prepare(request, policy);
        if (!prepared || !Write(path, std::string(bytes.size(), 'y')))
            return EXIT_FAILURE;
        ok &= Check(!prepared->ConsumeForLaunch(policy) && !prepared->HasValue(),
                    "same-size content modification refused");
        if (!Write(path, bytes))
            return EXIT_FAILURE;
        prepared = PreparedToolRequest::Prepare(request, policy);
        const auto old = fixture.Root / "old.exe";
        fs::rename(path, old);
        if (!prepared || !Write(path, bytes))
            return EXIT_FAILURE;
        ok &= Check(!prepared->ConsumeForLaunch(policy), "same bytes at different identity refused");
        fs::remove(path);
        fs::create_directory(path);
        ok &= Check(!Inspect(nullptr, request), "directory refused");
        fs::remove(path);
        fs::rename(old, path);
        auto alias = request;
        alias.Tool.Executable = fixture.Root / "." / "tool.exe";
        ok &= Check(!Inspect(nullptr, alias), "aliased path refused");
        auto badSize = request;
        --badSize.Tool.Expected.Size;
        ok &= Check(!Inspect(nullptr, badSize), "wrong approved size refused");
        auto expired = request;
        expired.Deadline = ue::execution::MonotonicClock::now();
        const auto result = Inspect(nullptr, expired);
        ok &= Check(!result && result.error() == std::errc::timed_out, "expired before native read");
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Windows evidence fixture error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
#endif
