#pragma once

#include <cstddef>

// Test-only adapter: call the real provider except at one explicit failure
// boundary. The installed library never includes or exports these hooks.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <bcrypt.h>
#else
#include <openssl/crypto.h>
#include <openssl/evp.h>
#endif

namespace ue::product_test
{
    enum class EFailure
    {
        None,
        Provider,
        Context,
        Initialize,
        Update,
        Finish
    };

    struct SControl
    {
        EFailure Failure = EFailure::None;
        unsigned Injected = 0;
        unsigned Providers = 0;
        unsigned Contexts = 0;
    };

    inline SControl Control{};

    inline bool Fail(EFailure stage) noexcept
    {
        if (Control.Failure != stage)
            return false;
        ++Control.Injected;
        return true;
    }

#if defined(_WIN32)
    inline NTSTATUS Open(BCRYPT_ALG_HANDLE* result, LPCWSTR id, LPCWSTR implementation,
                         ULONG flags) noexcept
    {
        if (Fail(EFailure::Provider))
            return static_cast<NTSTATUS>(-1);
        const auto status = BCryptOpenAlgorithmProvider(result, id, implementation, flags);
        if (status >= 0)
            ++Control.Providers;
        return status;
    }

    inline NTSTATUS Close(BCRYPT_ALG_HANDLE handle, ULONG flags) noexcept
    {
        const auto status = BCryptCloseAlgorithmProvider(handle, flags);
        if (status >= 0)
            --Control.Providers;
        return status;
    }

    inline NTSTATUS Create(BCRYPT_ALG_HANDLE algorithm, BCRYPT_HASH_HANDLE* result,
                           PUCHAR object, ULONG objectSize, PUCHAR secret, ULONG secretSize,
                           ULONG flags) noexcept
    {
        if (Fail(EFailure::Context))
            return static_cast<NTSTATUS>(-1);
        const auto status =
            BCryptCreateHash(algorithm, result, object, objectSize, secret, secretSize, flags);
        if (status >= 0)
            ++Control.Contexts;
        return status;
    }

    inline NTSTATUS Destroy(BCRYPT_HASH_HANDLE handle) noexcept
    {
        const auto status = BCryptDestroyHash(handle);
        if (status >= 0)
            --Control.Contexts;
        return status;
    }

    inline NTSTATUS Update(BCRYPT_HASH_HANDLE handle, PUCHAR data, ULONG size, ULONG flags) noexcept
    {
        if (Fail(EFailure::Update))
            return static_cast<NTSTATUS>(-1);
        return BCryptHashData(handle, data, size, flags);
    }

    inline NTSTATUS Finish(BCRYPT_HASH_HANDLE handle, PUCHAR output, ULONG size,
                           ULONG flags) noexcept
    {
        if (Fail(EFailure::Finish))
            return static_cast<NTSTATUS>(-1);
        return BCryptFinishHash(handle, output, size, flags);
    }
#else
    inline unsigned long Version() noexcept
    {
        return Fail(EFailure::Provider) ? 0UL : OpenSSL_version_num();
    }

    inline EVP_MD_CTX* Create() noexcept
    {
        if (Fail(EFailure::Context))
            return nullptr;
        auto* result = EVP_MD_CTX_new();
        if (result)
            ++Control.Contexts;
        return result;
    }

    inline void Destroy(EVP_MD_CTX* handle) noexcept
    {
        EVP_MD_CTX_free(handle);
        if (handle)
            --Control.Contexts;
    }

    inline int Initialize(EVP_MD_CTX* handle, const EVP_MD* digest, ENGINE* engine) noexcept
    {
        return Fail(EFailure::Initialize) ? 0 : EVP_DigestInit_ex(handle, digest, engine);
    }

    inline int Update(EVP_MD_CTX* handle, const void* data, std::size_t size) noexcept
    {
        return Fail(EFailure::Update) ? 0 : EVP_DigestUpdate(handle, data, size);
    }

    inline int Finish(EVP_MD_CTX* handle, unsigned char* output, unsigned* size) noexcept
    {
        return Fail(EFailure::Finish) ? 0 : EVP_DigestFinal_ex(handle, output, size);
    }
#endif
} // namespace ue::product_test
