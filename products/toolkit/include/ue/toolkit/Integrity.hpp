#pragma once

#include <ue/foundation/Result.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

namespace ue::toolkit
{
    using Sha256Digest = std::array<std::byte, 32>;
    using Sha256Hex = std::array<char, 64>;

    [[nodiscard]] TResult<Sha256Digest> ParseSha256(std::string_view text) noexcept;
    [[nodiscard]] Sha256Hex FormatSha256(const Sha256Digest& digest) noexcept;

    class Sha256Hasher final
    {
    public:
        Sha256Hasher(const Sha256Hasher&) = delete;
        Sha256Hasher& operator=(const Sha256Hasher&) = delete;
        Sha256Hasher(Sha256Hasher&&) noexcept;
        Sha256Hasher& operator=(Sha256Hasher&&) noexcept;
        ~Sha256Hasher();

        [[nodiscard]] static TResult<Sha256Hasher> Create() noexcept;
        [[nodiscard]] TResult<void> Update(std::span<const std::byte> bytes) noexcept;
        // Consumes the provider state on success or failure.
        [[nodiscard]] TResult<Sha256Digest> Finish() noexcept;

    private:
        struct SState;
        explicit Sha256Hasher(std::unique_ptr<SState> state) noexcept;

        std::unique_ptr<SState> State_;
    };

    [[nodiscard]] TResult<Sha256Digest> ComputeSha256(std::span<const std::byte> bytes) noexcept;
} // namespace ue::toolkit
