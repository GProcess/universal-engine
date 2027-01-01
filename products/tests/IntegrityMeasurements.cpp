#include <ue/toolkit/Integrity.hpp>

#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#else
#include <chrono>
#endif

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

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
#else
#include <openssl/evp.h>
#endif

namespace
{
    using namespace ue::toolkit;

    bool Direct(std::span<const std::byte> bytes, std::size_t chunkSize,
                const Sha256Digest& expected)
    {
        Sha256Digest digest{};
        auto* output = reinterpret_cast<unsigned char*>(digest.data());
#if defined(_WIN32)
        BCRYPT_ALG_HANDLE algorithm = nullptr;
        BCRYPT_HASH_HANDLE hash = nullptr;
        bool ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0;
        if (ok)
            ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
        while (ok && !bytes.empty())
        {
            const auto chunk = bytes.first(std::min(chunkSize, bytes.size()));
            auto* data = reinterpret_cast<PUCHAR>(const_cast<std::byte*>(chunk.data()));
            ok = BCryptHashData(hash, data, static_cast<ULONG>(chunk.size()), 0) >= 0;
            bytes = bytes.subspan(chunk.size());
        }
        if (ok)
            ok = BCryptFinishHash(hash, output, static_cast<ULONG>(digest.size()), 0) >= 0;
        if (hash)
            ok = (BCryptDestroyHash(hash) >= 0) && ok;
        if (algorithm)
            ok = (BCryptCloseAlgorithmProvider(algorithm, 0) >= 0) && ok;
#else
        auto* hash = EVP_MD_CTX_new();
        bool ok = hash && EVP_DigestInit_ex(hash, EVP_sha256(), nullptr) == 1;
        while (ok && !bytes.empty())
        {
            const auto chunk = bytes.first(std::min(chunkSize, bytes.size()));
            ok = EVP_DigestUpdate(hash, chunk.data(), chunk.size()) == 1;
            bytes = bytes.subspan(chunk.size());
        }
        unsigned length = 0;
        if (ok)
            ok = EVP_DigestFinal_ex(hash, output, &length) == 1 && length == digest.size();
        EVP_MD_CTX_free(hash);
#endif
        return ok && digest == expected;
    }

    bool Wrapped(std::span<const std::byte> bytes, std::size_t chunkSize,
                 const Sha256Digest& expected)
    {
        auto hash = Sha256Hasher::Create();
        if (!hash)
            return false;
        while (!bytes.empty())
        {
            const auto chunk = bytes.first(std::min(chunkSize, bytes.size()));
            if (!hash->Update(chunk))
                return false;
            bytes = bytes.subspan(chunk.size());
        }
        const auto result = hash->Finish();
        return result && *result == expected;
    }

    bool Compare(std::string_view name, std::span<const std::byte> bytes, std::size_t chunkSize,
                 std::string_view hex)
    {
        const auto digest = ParseSha256(hex);
        if (!digest)
            return false;
        const auto direct = [&] { return Direct(bytes, chunkSize, *digest); };
        const auto wrapped = [&] { return Wrapped(bytes, chunkSize, *digest); };
        if (!direct() || !wrapped())
            return false;
        constexpr unsigned iterations = 32;
#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        using namespace ue::benchmarks;
        SAllocationStats reference{}, toolkit{};
        {
            const AllocationScope scope{reference};
            for (unsigned index = 0; index < iterations; ++index)
                if (!direct())
                    return false;
        }
        {
            const AllocationScope scope{toolkit};
            for (unsigned index = 0; index < iterations; ++index)
                if (!wrapped())
                    return false;
        }
        if (reference.Allocations != reference.Deallocations ||
            toolkit.Allocations != toolkit.Deallocations || toolkit.Allocations == 0)
            return false;
        std::cout << name << " operations=" << iterations
                  << " reference_allocations=" << reference.Allocations
                  << " reference_bytes=" << reference.RequestedBytes
                  << " toolkit_allocations=" << toolkit.Allocations
                  << " toolkit_bytes=" << toolkit.RequestedBytes << '\n';
#else
        using Clock = std::chrono::steady_clock;
        const auto measure = [](auto&& operation, double& elapsed)
        {
            const auto start = Clock::now();
            for (unsigned index = 0; index < iterations; ++index)
                if (!operation())
                    return false;
            elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count() /
                      static_cast<double>(iterations);
            return true;
        };
        std::array<double, 7> reference{}, toolkit{};
        for (std::size_t index = 0; index < reference.size(); ++index)
        {
            const bool ok =
                index % 2 == 0
                    ? measure(direct, reference[index]) && measure(wrapped, toolkit[index])
                    : measure(wrapped, toolkit[index]) && measure(direct, reference[index]);
            if (!ok)
                return false;
            std::cout << name << " sample=" << index + 1 << " direct_us=" << reference[index]
                      << " toolkit_us=" << toolkit[index] << '\n';
        }
        std::sort(reference.begin(), reference.end());
        std::sort(toolkit.begin(), toolkit.end());
        std::cout << name << " direct_min/median/max_us=" << reference.front() << '/'
                  << reference[3] << '/' << reference.back()
                  << " toolkit_min/median/max_us=" << toolkit.front() << '/' << toolkit[3] << '/'
                  << toolkit.back() << '\n';
#endif
        return true;
    }
} // namespace

int main()
{
    const std::string_view small = "abc";
    // Keep the fixture off the stack and outside both allocation scopes.
    static std::array<std::byte, 65536> large{};
    large.fill(std::byte{0x61});
    const bool success =
        Compare("SHA256-small", std::as_bytes(std::span{small}), small.size(),
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") &&
        Compare("SHA256-multi-chunk", large, 4096,
                "bf718b6f653bebc184e1479f1935b8da974d701b893afcf49e701f3e2f9f9c5a");
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
