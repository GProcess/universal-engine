#include <ue/toolkit/Integrity.hpp>

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// Win32 base types must precede CNG declarations.
#include <windows.h>

#include <bcrypt.h>
#elif defined(__linux__)
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/opensslv.h>
static_assert(OPENSSL_VERSION_MAJOR == 3 && OPENSSL_VERSION_MINOR == 5 &&
              OPENSSL_VERSION_PATCH == 10);
#else
#error Unsupported Toolkit integrity provider
#endif

#if defined(UE_TOOLKIT_PROVIDER_FAILURE_TEST)
#include "IntegrityFailureControl.hpp"
#if defined(_WIN32)
#define BCryptOpenAlgorithmProvider ue::product_test::Open
#define BCryptCloseAlgorithmProvider ue::product_test::Close
#define BCryptCreateHash ue::product_test::Create
#define BCryptDestroyHash ue::product_test::Destroy
#define BCryptHashData ue::product_test::Update
#define BCryptFinishHash ue::product_test::Finish
#else
#define OpenSSL_version_num ue::product_test::Version
#define EVP_MD_CTX_new ue::product_test::Create
#define EVP_MD_CTX_free ue::product_test::Destroy
#define EVP_DigestInit_ex ue::product_test::Initialize
#define EVP_DigestUpdate ue::product_test::Update
#define EVP_DigestFinal_ex ue::product_test::Finish
#endif
#endif

namespace ue::toolkit
{
    namespace
    {
        constexpr std::uint64_t MaximumHashBytes = (std::uint64_t{1} << 61U) - 1U;

        [[nodiscard]] int Nibble(char value) noexcept
        {
            if (value >= '0' && value <= '9')
                return value - '0';
            if (value >= 'a' && value <= 'f')
                return value - 'a' + 10;
            return -1;
        }
    } // namespace

    TResult<Sha256Digest> ParseSha256(std::string_view text) noexcept
    {
        Sha256Digest digest{};
        if (text.size() != digest.size() * 2)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        for (std::size_t index = 0; index < digest.size(); ++index)
        {
            const int high = Nibble(text[index * 2]);
            const int low = Nibble(text[index * 2 + 1]);
            if (high < 0 || low < 0)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            digest[index] = static_cast<std::byte>((high << 4) | low);
        }
        return digest;
    }

    Sha256Hex FormatSha256(const Sha256Digest& digest) noexcept
    {
        constexpr std::string_view digits = "0123456789abcdef";
        Sha256Hex hex{};
        for (std::size_t index = 0; index < digest.size(); ++index)
        {
            const auto value = std::to_integer<unsigned>(digest[index]);
            hex[index * 2] = digits[value >> 4U];
            hex[index * 2 + 1] = digits[value & 15U];
        }
        return hex;
    }

    struct Sha256Hasher::SState
    {
        std::uint64_t Bytes = 0;
#if defined(_WIN32)
        BCRYPT_ALG_HANDLE Algorithm = nullptr;
        BCRYPT_HASH_HANDLE Hash = nullptr;
        ~SState()
        {
            if (Hash)
                BCryptDestroyHash(Hash);
            if (Algorithm)
                BCryptCloseAlgorithmProvider(Algorithm, 0);
        }
#else
        EVP_MD_CTX* Hash = nullptr;
        ~SState()
        {
            EVP_MD_CTX_free(Hash);
        }
#endif
    };

    Sha256Hasher::Sha256Hasher(std::unique_ptr<SState> state) noexcept : State_(std::move(state))
    {
    }

    Sha256Hasher::Sha256Hasher(Sha256Hasher&&) noexcept = default;
    Sha256Hasher& Sha256Hasher::operator=(Sha256Hasher&&) noexcept = default;
    Sha256Hasher::~Sha256Hasher() = default;

    TResult<Sha256Hasher> Sha256Hasher::Create() noexcept
    {
        try
        {
            auto state = std::make_unique<SState>();
#if defined(_WIN32)
            if (BCryptOpenAlgorithmProvider(&state->Algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
                                            0) < 0 ||
                BCryptCreateHash(state->Algorithm, &state->Hash, nullptr, 0, nullptr, 0, 0) < 0)
                return std::unexpected(std::make_error_code(std::errc::io_error));
#else
            if (OpenSSL_version_num() != OPENSSL_VERSION_NUMBER)
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            state->Hash = EVP_MD_CTX_new();
            if (!state->Hash || EVP_DigestInit_ex(state->Hash, EVP_sha256(), nullptr) != 1)
                return std::unexpected(std::make_error_code(std::errc::io_error));
#endif
            return Sha256Hasher{std::move(state)};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }

    TResult<void> Sha256Hasher::Update(std::span<const std::byte> bytes) noexcept
    {
        if (!State_)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        if (bytes.size() > MaximumHashBytes - State_->Bytes)
        {
            State_.reset();
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }
        const auto count = bytes.size();
#if defined(_WIN32)
        while (!bytes.empty())
        {
            const auto size =
                std::min(bytes.size(), static_cast<std::size_t>(std::numeric_limits<ULONG>::max()));
            auto* data = reinterpret_cast<PUCHAR>(const_cast<std::byte*>(bytes.data()));
            if (BCryptHashData(State_->Hash, data, static_cast<ULONG>(size), 0) < 0)
            {
                State_.reset();
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }
            bytes = bytes.subspan(size);
        }
#else
        if (!bytes.empty() && EVP_DigestUpdate(State_->Hash, bytes.data(), bytes.size()) != 1)
        {
            State_.reset();
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }
#endif
        State_->Bytes += count;
        return {};
    }

    TResult<Sha256Digest> Sha256Hasher::Finish() noexcept
    {
        auto state = std::move(State_);
        if (!state)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        Sha256Digest digest{};
        auto* output = reinterpret_cast<unsigned char*>(digest.data());
#if defined(_WIN32)
        if (BCryptFinishHash(state->Hash, output, static_cast<ULONG>(digest.size()), 0) < 0)
            return std::unexpected(std::make_error_code(std::errc::io_error));
#else
        unsigned length = 0;
        if (EVP_DigestFinal_ex(state->Hash, output, &length) != 1 || length != digest.size())
            return std::unexpected(std::make_error_code(std::errc::io_error));
#endif
        return digest;
    }

    TResult<Sha256Digest> ComputeSha256(std::span<const std::byte> bytes) noexcept
    {
        auto hasher = Sha256Hasher::Create();
        if (!hasher)
            return std::unexpected(hasher.error());
        const auto result = hasher->Update(bytes);
        if (!result)
            return std::unexpected(result.error());
        return hasher->Finish();
    }
} // namespace ue::toolkit
