#include <ue/toolkit/Integrity.hpp>

#include "NativeSha256.hpp"

namespace ue::toolkit
{
    namespace
    {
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

    struct Sha256Hasher::SState : product_detail::NativeSha256State
    {
    };

    Sha256Hasher::Sha256Hasher(std::unique_ptr<SState> state) noexcept : State_(std::move(state))
    {
    }

    Sha256Hasher::Sha256Hasher(Sha256Hasher&&) noexcept = default;
    Sha256Hasher& Sha256Hasher::operator=(Sha256Hasher&&) noexcept = default;
    Sha256Hasher::~Sha256Hasher() = default;

    TResult<Sha256Hasher> Sha256Hasher::Create() noexcept
    {
        auto state = product_detail::CreateNativeSha256<SState>();
        if (!state)
            return std::unexpected(state.error());
        return Sha256Hasher{std::move(*state)};
    }

    TResult<void> Sha256Hasher::Update(std::span<const std::byte> bytes) noexcept
    {
        return product_detail::UpdateNativeSha256(State_, bytes);
    }

    TResult<Sha256Digest> Sha256Hasher::Finish() noexcept
    {
        return product_detail::FinishNativeSha256(std::move(State_));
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
