#include "../development/src/LinuxToolEvidence.hpp"

#if defined(__linux__)
#include <openssl/evp.h>

#include <cstdlib>
#include <fstream>
#include <iostream>

namespace
{
    using namespace ue::development::detail;
    using namespace std::chrono_literals;
    namespace fs = std::filesystem;

    // Independent SHA-256 fixture; production must use the approved provider.
    class FixtureHasher final
    {
    public:
        static ue::TResult<FixtureHasher> Create() noexcept
        {
            FixtureHasher result;
            if (!result.Hash_ || EVP_DigestInit_ex(result.Hash_.get(), EVP_sha256(), nullptr) != 1)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return result;
        }
        ue::TResult<void> Update(std::span<const std::byte> bytes) noexcept
        {
            if (EVP_DigestUpdate(Hash_.get(), bytes.data(), bytes.size()) != 1)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return {};
        }
        ue::TResult<std::array<std::byte, 32>> Finish() noexcept
        {
            std::array<std::byte, 32> digest{};
            unsigned length = 0;
            if (EVP_DigestFinal_ex(Hash_.get(), reinterpret_cast<unsigned char*>(digest.data()),
                                   &length) != 1 ||
                length != digest.size())
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return digest;
        }

    private:
        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> Hash_{EVP_MD_CTX_new(),
                                                                      EVP_MD_CTX_free};
    };

    struct SFixture
    {
        fs::path Root;
        ~SFixture()
        {
            std::error_code error;
            fs::remove_all(Root, error);
        }
    };

    std::array<std::byte, 32> Digest(std::string_view hex)
    {
        std::array<std::byte, 32> result{};
        const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
        for (std::size_t i = 0; i < result.size(); ++i)
            result[i] = static_cast<std::byte>(digit(hex[2 * i]) * 16 + digit(hex[2 * i + 1]));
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
        return InspectLinuxExecutable<FixtureHasher>(request);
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
    char name[] = "/tmp/ue-tool-evidence-XXXXXX";
    if (!::mkdtemp(name))
        return EXIT_FAILURE;
    const SFixture fixture{fs::path{name}};
    const auto path = fixture.Root / "tool";
    const std::string bytes(8193, 'x');
    if (!Write(path, bytes))
        return EXIT_FAILURE;
    struct stat identity{};
    if (::lstat(path.c_str(), &identity) != 0)
        return EXIT_FAILURE;
    SToolRequest request;
    request.Tool.Id = "tool.fixture";
    request.Tool.Executable = path;
    request.Tool.Version = "fixture";
    request.Tool.Provenance = "host-record";
    request.Tool.Expected.Identity = {static_cast<std::uint64_t>(identity.st_dev),
                                      static_cast<std::uint64_t>(identity.st_ino), 0};
    request.Tool.Expected.Digest =
        Digest("e5c8309afda18ec4ec225ada92dab2d5768f7d845d8cebf2b9968392a6bfd6de");
    request.Tool.Expected.Size = bytes.size();
    request.WorkingDirectory = fixture.Root;
    request.WorkspaceIncarnation = 1;
    request.Effect = "fixture";
    request.Deadline = ue::execution::MonotonicClock::now() + 1h;
    request.CleanupWait = 1s;
    request.ProcessLimit = 1;
    const SToolAdmissionPolicy policy{nullptr, Allow, Allow, Allow, Allow, Inspect};
    const auto actual = InspectLinuxExecutable<FixtureHasher>(request);
    bool ok = Check(actual && *actual == request.Tool.Expected,
                    "native identity and known SHA-256 across three chunks");
    auto prepared = PreparedToolRequest::Prepare(request, policy);
    if (!prepared || !Write(path, std::string(bytes.size(), 'y')))
        return EXIT_FAILURE;
    ok &= Check(!prepared->ConsumeForLaunch(policy) && !prepared->HasValue(),
                "same-size modified bytes denied by fresh inspection");
    if (!Write(path, bytes))
        return EXIT_FAILURE;
    prepared = PreparedToolRequest::Prepare(request, policy);
    const auto old = fixture.Root / "old";
    fs::rename(path, old);
    if (!prepared || !Write(path, bytes))
        return EXIT_FAILURE;
    ok &= Check(!prepared->ConsumeForLaunch(policy), "same bytes at different inode denied");
    fs::remove(path);
    fs::create_symlink(old, path);
    ok &= Check(!InspectLinuxExecutable<FixtureHasher>(request), "final symlink refused");
    fs::remove(path);
    if (::mkfifo(path.c_str(), 0600) != 0)
        return EXIT_FAILURE;
    ok &= Check(!InspectLinuxExecutable<FixtureHasher>(request), "FIFO refused before open");
    fs::remove(path);
    fs::rename(old, path);
    auto badSize = request;
    --badSize.Tool.Expected.Size;
    ok &= Check(!InspectLinuxExecutable<FixtureHasher>(badSize), "incorrect approved size refused");
    auto expired = request;
    expired.Deadline = ue::execution::MonotonicClock::now();
    const auto result = InspectLinuxExecutable<FixtureHasher>(expired);
    ok &= Check(!result && result.error() == std::errc::timed_out, "expired before native read");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
#endif
