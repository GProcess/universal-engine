#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <openssl/crypto.h>
#include <openssl/ssl.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>

static_assert(OPENSSL_VERSION_MAJOR == 3);
static_assert(OPENSSL_VERSION_MINOR == 5);
static_assert(OPENSSL_VERSION_PATCH == 10);

namespace
{
    bool LoadedFrom(const wchar_t* name, const std::filesystem::path& bin)
    {
        const auto module = GetModuleHandleW(name);
        if (!module)
            return false;

        std::array<wchar_t, 32768> path{};
        const auto length =
            GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0 || length >= path.size())
            return false;

        std::error_code error;
        const auto loaded = std::filesystem::path(std::wstring(path.data(), length));
        return std::filesystem::equivalent(loaded, bin / name, error) && !error;
    }
} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2 || OpenSSL_version_num() != OPENSSL_VERSION_NUMBER)
        return EXIT_FAILURE;

    auto* context = SSL_CTX_new(TLS_method());
    if (!context)
        return EXIT_FAILURE;
    SSL_CTX_free(context);

    const auto bin = std::filesystem::path(argv[1]) / "bin";
    if (!LoadedFrom(L"libcrypto-3-x64.dll", bin) || !LoadedFrom(L"libssl-3-x64.dll", bin))
    {
        std::cerr << "Unexpected OpenSSL runtime module location.\n";
        return EXIT_FAILURE;
    }

    std::cout << "Qualified OpenSSL headers and loaded DLLs: ";
    std::cout << OpenSSL_version(OPENSSL_VERSION) << '\n';
    return EXIT_SUCCESS;
}
