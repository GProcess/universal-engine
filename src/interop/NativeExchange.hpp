#pragma once

#include "BoundedContribution.h"
#include "BoundedExchange.hpp"

#include <cstring>
#include <memory>

namespace ue::interop
{
    static_assert(MaximumFrameSize == UE_BOUNDED_FRAME_CAPACITY &&
                  BoundedProfile == UE_BOUNDED_PROFILE);
    static_assert(sizeof(ue_contribution_description) == UE_CONTRIBUTION_DESCRIPTION_V1_SIZE);
    static_assert(sizeof(ue_contribution_query_result) == UE_CONTRIBUTION_QUERY_V1_SIZE);

    // Supplied by trusted embedding code only. The aliasing lease must pin both
    // the active instance and the module supplying all three exact symbols.
    struct SNativeExchangeSource
    {
        std::shared_ptr<void> Instance;
        decltype(&ue_extension_bounded_query) Query;
        decltype(&ue_extension_bounded_describe) Describe;
        decltype(&ue_extension_bounded_invoke) Invoke;
    };

    struct SNativeExchangePolicy
    {
        bool (*Authorize)(const SNativeExchangeSource&, const SExchange*, void*) noexcept = nullptr;
        void* Context = nullptr;
    };

    struct SNativeExchangeError
    {
        std::error_code Error;
        bool Called = false;
        ue_abi_status Status = UE_ABI_OK;
    };

    class NativeExchange final
    {
    public:
        [[nodiscard]] static TResult<std::unique_ptr<NativeExchange>>
        Open(SNativeExchangeSource source, std::span<const SExchange> definitions,
             SNativeExchangePolicy policy)
        {
            if (!source.Instance || !source.Instance.use_count() || !source.Query ||
                !source.Describe || !source.Invoke || definitions.empty())
                return detail::Invalid();
            const auto admitted = [&]
            { return policy.Authorize && policy.Authorize(source, nullptr, policy.Context); };
            if (!admitted())
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            ue_contribution_query_result query{};
            auto status = source.Query(source.Instance.get(), UE_BOUNDED_ABI_MAJOR,
                                       UE_BOUNDED_ABI_MINOR, UE_CONTRIBUTION_QUERY_V1_SIZE, &query);
            if (status != UE_ABI_OK)
                return std::unexpected(Error(status));
            if (query.abi_major != UE_BOUNDED_ABI_MAJOR || query.abi_minor != UE_BOUNDED_ABI_MINOR)
                return std::unexpected(std::make_error_code(std::errc::protocol_not_supported));
            if (query.struct_size != sizeof(query) || !query.count ||
                query.count > UE_CONTRIBUTION_MAX_COUNT)
                return detail::ProtocolError();
            detail::ExchangeCatalog catalog;
            for (std::uint32_t i = 0; i < query.count; ++i)
            {
                if (!admitted())
                    return std::unexpected(std::make_error_code(std::errc::permission_denied));
                ue_contribution_description item{};
                status = source.Describe(source.Instance.get(), i,
                                         UE_CONTRIBUTION_DESCRIPTION_V1_SIZE, &item);
                if (status != UE_ABI_OK)
                    return std::unexpected(Error(status));
                if (item.struct_size != sizeof(item) || item.profile != BoundedProfile)
                    return detail::ProtocolError();
                const auto read = [](const char(&field)[UE_CONTRIBUTION_ID_CAPACITY])
                {
                    return process::interaction::detail::ReadIdentity(
                        std::as_bytes(std::span{field}));
                };
                const auto added = catalog.Append(
                    {read(item.id),
                     {item.version_major, item.version_minor, item.version_patch},
                     read(item.kind),
                     read(item.contract_id),
                     {item.contract_major, item.contract_minor, item.contract_patch}},
                    definitions);
                if (!added)
                    return std::unexpected(added.error());
            }
            if (!admitted())
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            auto* owner = new (std::nothrow) NativeExchange{std::move(source), catalog};
            if (!owner)
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            return std::unique_ptr<NativeExchange>{owner};
        }

        // Serial observation of the admitted catalogue. No producer callback.
        [[nodiscard]] bool Supports(const SExchange& selected) const noexcept
        {
            return Catalog_.Find(selected).has_value();
        }

        [[nodiscard]] std::expected<std::size_t, SNativeExchangeError>
        Invoke(const SExchange& selected, std::span<const std::byte> input,
               std::span<std::byte> output, SNativeExchangePolicy policy) noexcept
        {
            const detail::Operation lock{Busy_};
            const auto refused = [](std::errc error)
            { return std::unexpected(SNativeExchangeError{std::make_error_code(error)}); };
            if (!lock.Acquired)
                return refused(std::errc::device_or_resource_busy);
            const auto ordinal = Catalog_.Find(selected);
            if (!ordinal || detail::Overlaps(input, output) || Catalog_.Aliases(output) ||
                detail::Overlaps(std::as_bytes(std::span{this, 1}), output))
                return refused(std::errc::invalid_argument);
            if (const auto check = InspectValue(input, selected.Input); !check)
                return std::unexpected(SNativeExchangeError{check.error()});
            // Bound producer writes even when a caller offers more space.
            const auto capacity =
                static_cast<std::uint32_t>(std::min(output.size(), MaximumFrameSize));
            if (!capacity)
                return refused(std::errc::message_size);
            std::array<std::uint8_t, MaximumFrameSize> staged{};
            std::uint32_t written = 0;
            if (!policy.Authorize || !policy.Authorize(Source_, &selected, policy.Context))
                return refused(std::errc::permission_denied);
            const auto status = Source_.Invoke(Source_.Instance.get(), *ordinal,
                                               reinterpret_cast<const std::uint8_t*>(input.data()),
                                               static_cast<std::uint32_t>(input.size()),
                                               staged.data(), capacity, &written);
            if (status != UE_ABI_OK || !written || written > capacity)
                return std::unexpected(
                    SNativeExchangeError{status != UE_ABI_OK && !written
                                             ? Error(status)
                                             : std::make_error_code(std::errc::protocol_error),
                                         true, status});
            const auto bytes = std::as_bytes(std::span{staged}.first(written));
            if (auto check = InspectValue(bytes, selected.Output); !check)
                return std::unexpected(SNativeExchangeError{check.error(), true, status});
            std::memcpy(output.data(), bytes.data(), written);
            return written;
        }

    private:
        NativeExchange(SNativeExchangeSource source, detail::ExchangeCatalog catalog) noexcept
            : Source_(std::move(source)), Catalog_(catalog)
        {
        }
        static std::error_code Error(ue_abi_status status) noexcept
        {
            switch (status)
            {
            case UE_ABI_INVALID_ARGUMENT:
                return std::make_error_code(std::errc::invalid_argument);
            case UE_ABI_INCOMPATIBLE_VERSION:
                return std::make_error_code(std::errc::protocol_not_supported);
            case UE_ABI_INSUFFICIENT_CAPACITY:
                return std::make_error_code(std::errc::message_size);
            case UE_ABI_RESOURCE_EXHAUSTED:
                return std::make_error_code(std::errc::not_enough_memory);
            case UE_ABI_INTERNAL_ERROR:
                return std::make_error_code(std::errc::io_error);
            default:
                return std::make_error_code(std::errc::protocol_error);
            }
        }
        SNativeExchangeSource Source_;
        detail::ExchangeCatalog Catalog_;
        std::atomic_bool Busy_{false};
    };
} // namespace ue::interop
