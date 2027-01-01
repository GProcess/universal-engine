#pragma once

#include <ue/foundation/Result.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <span>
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
#error Unsupported optional product integrity provider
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

namespace ue::product_detail
{
    inline constexpr std::uint64_t MaximumHashBytes = (std::uint64_t{1} << 61U) - 1U;

    struct NativeSha256State
    {
        NativeSha256State() = default;
        NativeSha256State(const NativeSha256State&) = delete;
        NativeSha256State& operator=(const NativeSha256State&) = delete;
        std::uint64_t Bytes = 0;
#if defined(_WIN32)
        BCRYPT_ALG_HANDLE Algorithm = nullptr;
        BCRYPT_HASH_HANDLE Hash = nullptr;
        ~NativeSha256State()
        {
            if (Hash)
                BCryptDestroyHash(Hash);
            if (Algorithm)
                BCryptCloseAlgorithmProvider(Algorithm, 0);
        }
#else
        EVP_MD_CTX* Hash = nullptr;
        ~NativeSha256State()
        {
            EVP_MD_CTX_free(Hash);
        }
#endif
    };

    template <typename State>
    [[nodiscard]] TResult<std::unique_ptr<State>> CreateNativeSha256() noexcept
    {
        try
        {
            auto state = std::make_unique<State>();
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
            return state;
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }

    template <typename State>
    [[nodiscard]] TResult<void> UpdateNativeSha256(std::unique_ptr<State>& state,
                                                   std::span<const std::byte> bytes) noexcept
    {
        if (!state)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        if (bytes.size() > MaximumHashBytes - state->Bytes)
        {
            state.reset();
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }
        const auto count = bytes.size();
#if defined(_WIN32)
        while (!bytes.empty())
        {
            const auto size =
                std::min(bytes.size(), static_cast<std::size_t>(std::numeric_limits<ULONG>::max()));
            auto* data = reinterpret_cast<PUCHAR>(const_cast<std::byte*>(bytes.data()));
            if (BCryptHashData(state->Hash, data, static_cast<ULONG>(size), 0) < 0)
            {
                state.reset();
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }
            bytes = bytes.subspan(size);
        }
#else
        if (!bytes.empty() && EVP_DigestUpdate(state->Hash, bytes.data(), bytes.size()) != 1)
        {
            state.reset();
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }
#endif
        state->Bytes += count;
        return {};
    }

    template <typename State>
    [[nodiscard]] TResult<std::array<std::byte, 32>>
    FinishNativeSha256(std::unique_ptr<State> state) noexcept
    {
        if (!state)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        std::array<std::byte, 32> digest{};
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

    // Private adapter for independently installed optional products. Both
    // use the same provider implementation without linking one SDK to another.
    class NativeSha256Hasher final
    {
    public:
        NativeSha256Hasher(const NativeSha256Hasher&) = delete;
        NativeSha256Hasher& operator=(const NativeSha256Hasher&) = delete;
        NativeSha256Hasher(NativeSha256Hasher&&) noexcept = default;
        NativeSha256Hasher& operator=(NativeSha256Hasher&&) noexcept = default;

        [[nodiscard]] static TResult<NativeSha256Hasher> Create() noexcept
        {
            auto state = CreateNativeSha256<NativeSha256State>();
            if (!state)
                return std::unexpected(state.error());
            return NativeSha256Hasher{std::move(*state)};
        }

        [[nodiscard]] TResult<void> Update(std::span<const std::byte> bytes) noexcept
        {
            return UpdateNativeSha256(State_, bytes);
        }

        [[nodiscard]] TResult<std::array<std::byte, 32>> Finish() noexcept
        {
            return FinishNativeSha256(std::move(State_));
        }

    private:
        explicit NativeSha256Hasher(std::unique_ptr<NativeSha256State> state) noexcept
            : State_(std::move(state))
        {
        }
        std::unique_ptr<NativeSha256State> State_;
    };
} // namespace ue::product_detail

#if defined(UE_TOOLKIT_PROVIDER_FAILURE_TEST)
#if defined(_WIN32)
#undef BCryptOpenAlgorithmProvider
#undef BCryptCloseAlgorithmProvider
#undef BCryptCreateHash
#undef BCryptDestroyHash
#undef BCryptHashData
#undef BCryptFinishHash
#else
#undef OpenSSL_version_num
#undef EVP_MD_CTX_new
#undef EVP_MD_CTX_free
#undef EVP_DigestInit_ex
#undef EVP_DigestUpdate
#undef EVP_DigestFinal_ex
#endif
#endif
