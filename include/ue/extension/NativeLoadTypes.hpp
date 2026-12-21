#pragma once

#include <ue/extension/Dependencies.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

namespace ue::extension
{
    inline constexpr std::size_t MaxNativeArtifactBytes = 16 * 1024 * 1024;
    inline constexpr std::size_t MaxNativeRetainedAttempts = 128;
    inline constexpr std::size_t MaxNativeRetainedBytes = 256 * 1024 * 1024;

    enum class ENativeLoadPhase
    {
        Selection,
        Environment,
        Preparation,
        Integrity,
        Trust,
        Retention,
        Load,
        Symbol,
        Abi
    };

    enum class ENativeLoadReason
    {
        NoNextCandidate,
        InvalidCandidate,
        Busy,
        SessionFailed,
        CandidateMismatch,
        EnvironmentRefused,
        UnsupportedPlatform,
        UnsupportedAbi,
        InvalidPath,
        ProtectionUnavailable,
        ArtifactLimit,
        NativeFailure,
        DigestMismatch,
        TrustRefused,
        ResourceExhausted,
        RetentionLimit,
        ForeignModule,
        MissingSymbol,
        ForeignSymbol,
        AbiFailure
    };

    enum class ENativeErrorDomain
    {
        None,
        Win32,
        NtStatus,
        Posix,
        OpenSsl,
        DynamicLoader
    };

    struct SNativeLoadFailure
    {
        ENativeLoadPhase Phase;
        ENativeLoadReason Reason;
        ENativeErrorDomain Domain = ENativeErrorDomain::None;
        std::uint64_t NativeCode = 0;
        std::array<char, 256> Diagnostic{};
        std::optional<abi::SAbiFailure> AbiFailure;

        [[nodiscard]] bool NativeCodeMayHaveRun() const noexcept
        {
            return Phase == ENativeLoadPhase::Load || Phase == ENativeLoadPhase::Symbol ||
                   Phase == ENativeLoadPhase::Abi;
        }
    };

    // Trusted host policy, not an extension callback. An affirmative answer
    // attests the actual environment, including loader redirection, preloaded
    // modules, native imports, search paths and protected location on Windows.
    // The host must maintain these conditions until native execution completes.
    enum class ENativeEnvironmentStage
    {
        Prepare,
        Load
    };

    using NativeEnvironmentOperation = bool (*)(ENativeEnvironmentStage, const ExtensionMetadata&,
                                                const std::filesystem::path&, void*) noexcept;

    struct SNativeEnvironmentPolicy
    {
        NativeEnvironmentOperation Evaluate = nullptr;
        void* Context = nullptr;
    };

    namespace detail
    {
        [[nodiscard]] inline SNativeLoadFailure
        NativeFailure(ENativeLoadPhase phase, ENativeLoadReason reason,
                      ENativeErrorDomain domain = ENativeErrorDomain::None, std::uint64_t code = 0,
                      std::string_view diagnostic = {}) noexcept
        {
            SNativeLoadFailure failure{phase, reason, domain, code, {}, {}};
            const auto count = std::min(diagnostic.size(), failure.Diagnostic.size() - 1);
            std::copy_n(diagnostic.begin(), count, failure.Diagnostic.begin());
            return failure;
        }

        using DigestBytes = std::array<unsigned char, 32>;
        using DigestText = std::array<char, Sha256HexBytes>;

        [[nodiscard]] inline DigestText ToHex(const DigestBytes& bytes) noexcept
        {
            constexpr std::string_view digits = "0123456789abcdef";
            DigestText text{};
            for (std::size_t i = 0; i < bytes.size(); ++i)
            {
                text[2 * i] = digits[bytes[i] >> 4];
                text[2 * i + 1] = digits[bytes[i] & 15U];
            }
            return text;
        }
    } // namespace detail
} // namespace ue::extension
