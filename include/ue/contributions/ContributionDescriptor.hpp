#pragma once

#include <ue/Version.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>

#include <expected>
#include <optional>
#include <system_error>
#include <utility>

namespace ue::contributions
{
    class ContributionDescriptor final
    {
        class ConstructionKey final
        {
            friend class ContributionDescriptor;

            explicit ConstructionKey() noexcept = default;
        };

    public:
        // Only Create can supply the key required for in-place construction.
        ContributionDescriptor(const ConstructionKey&, information::ContributionId id,
                               SVersion version, information::ContributionKindId kind,
                               std::optional<information::ExtensionId> origin) noexcept
            : Id_(std::move(id)), Kind_(std::move(kind)), Version_(version),
              Origin_(std::move(origin))
        {
        }

        ContributionDescriptor(const ContributionDescriptor&) = default;

        ContributionDescriptor(ContributionDescriptor&& other) noexcept
            : Id_(std::move(other.Id_)), Kind_(std::move(other.Kind_)), Version_(other.Version_),
              Origin_(std::move(other.Origin_))
        {
            other.Origin_.reset();
        }

        ContributionDescriptor& operator=(const ContributionDescriptor&) = delete;
        ContributionDescriptor& operator=(ContributionDescriptor&&) = delete;

        [[nodiscard]] static TResult<ContributionDescriptor>
        Create(information::ContributionId id, SVersion version,
               information::ContributionKindId kind,
               std::optional<information::ExtensionId> origin = std::nullopt)
        {
            if (!id.HasValue() || !kind.HasValue() || (origin && !origin->HasValue()))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return TResult<ContributionDescriptor>{std::in_place,   ConstructionKey{},
                                                   std::move(id),   version,
                                                   std::move(kind), std::move(origin)};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Id_.HasValue() && Kind_.HasValue() && (!Origin_ || Origin_->HasValue());
        }

        [[nodiscard]] const information::ContributionId& Id() const& noexcept
        {
            return Id_;
        }

        const information::ContributionId& Id() const&& = delete;

        [[nodiscard]] const information::ContributionKindId& Kind() const& noexcept
        {
            return Kind_;
        }

        const information::ContributionKindId& Kind() const&& = delete;

        [[nodiscard]] SVersion Version() const noexcept
        {
            return Version_;
        }

        [[nodiscard]] const std::optional<information::ExtensionId>& Origin() const& noexcept
        {
            return Origin_;
        }

        const std::optional<information::ExtensionId>& Origin() const&& = delete;

    private:
        information::ContributionId Id_;
        information::ContributionKindId Kind_;
        SVersion Version_;
        std::optional<information::ExtensionId> Origin_;
    };
} // namespace ue::contributions
