#pragma once

#include "ExplicitAdapters.hpp"

#include <ue/process/ExternalProtocol.hpp>

#include <array>
#include <atomic>
#include <optional>

namespace ue::interop
{
    inline constexpr std::size_t MaximumFrameSize =
        boundary::FrameHeaderSize + boundary::FrameMetadataSize +
        2 * boundary::MaximumIdentitySize + MaximumValueSize;
    inline constexpr std::uint32_t BoundedProfile = 3;

    struct SExchangeIdentity
    {
        std::string_view Id;
        SVersion Version;
        std::string_view Kind;
        std::string_view Contract;
        SVersion ContractVersion;
    };

    // Host-owned, immutable, stable through the entire session. A pointer to
    // this exact object selects the route. An ordinal from a peer never does.
    struct SExchange
    {
        SExchangeIdentity Identity;
        SExpectedValue Input;
        SExpectedValue Output;
    };

    namespace detail
    {
        [[nodiscard]] inline std::unexpected<std::error_code> ProtocolError() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::protocol_error));
        }

        struct Operation final
        {
            std::atomic_bool& Busy;
            const bool Acquired;
            explicit Operation(std::atomic_bool& flag) noexcept
                : Busy(flag), Acquired(!flag.exchange(true, std::memory_order_acquire))
            {
            }
            Operation(const Operation&) = delete;
            Operation& operator=(const Operation&) = delete;
            ~Operation()
            {
                if (Acquired)
                    Busy.store(false, std::memory_order_release);
            }
        };

        // Build privately. The owner publishes only after all entries match.
        class ExchangeCatalog final
        {
        public:
            [[nodiscard]] TResult<void> Append(const SExchangeIdentity& peer,
                                               std::span<const SExchange> definitions) noexcept
            {
                if (Count_ == Entries_.size())
                    return TooLarge();
                if (!process::interaction::detail::ValidIdentity(peer.Id) ||
                    !process::interaction::detail::ValidIdentity(peer.Kind) ||
                    !process::interaction::detail::ValidIdentity(peer.Contract))
                    return ProtocolError();
                const SExchange* match = nullptr;
                for (const auto& entry : definitions)
                {
                    const auto& id = entry.Identity;
                    if (id.Id != peer.Id || !EqualVersion(id.Version, peer.Version))
                        continue;
                    if (match || id.Kind != peer.Kind || id.Contract != peer.Contract ||
                        !EqualVersion(id.ContractVersion, peer.ContractVersion))
                        return ProtocolError();
                    match = &entry;
                }
                if (!match || Find(*match))
                    return ProtocolError();
                if (auto check = ValidateAssociation(match->Input); !check)
                    return check;
                if (auto check = ValidateAssociation(match->Output); !check)
                    return check;
                Entries_[Count_++] = match;
                return {};
            }

            [[nodiscard]] std::optional<std::uint32_t> Find(const SExchange& entry) const noexcept
            {
                for (std::uint32_t i = 0; i < Count_; ++i)
                    if (Entries_[i] == &entry)
                        return i;
                return std::nullopt;
            }

            [[nodiscard]] bool Aliases(std::span<const std::byte> output) const noexcept
            {
                for (std::size_t i = 0; i < Count_; ++i)
                {
                    const auto& item = *Entries_[i];
                    if (Overlaps(std::as_bytes(std::span{&item, 1}), output) ||
                        Overlaps(Bytes(item.Identity.Id), output) ||
                        Overlaps(Bytes(item.Identity.Kind), output) ||
                        Overlaps(Bytes(item.Identity.Contract), output) ||
                        Overlaps(Bytes(item.Input.SemanticId), output) ||
                        Overlaps(Bytes(item.Output.SemanticId), output))
                        return true;
                }
                return false;
            }

        private:
            std::array<const SExchange*, process::interaction::MaxContributions> Entries_{};
            std::uint32_t Count_ = 0;
        };
    } // namespace detail
} // namespace ue::interop
