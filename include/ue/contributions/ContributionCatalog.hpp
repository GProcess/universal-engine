#pragma once

#include <ue/Version.hpp>
#include <ue/contributions/ContributionQuery.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/Identity.hpp>

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <system_error>
#include <vector>

namespace ue::contributions
{
    struct SContributionRegistration
    {
        ContributionView Contribution;
        EContributionAvailability Availability = EContributionAvailability::Unknown;
    };

    namespace detail
    {
        [[nodiscard]] inline constexpr bool
        IsValidContributionAvailability(EContributionAvailability availability) noexcept
        {
            return availability == EContributionAvailability::Unknown ||
                   availability == EContributionAvailability::Unavailable ||
                   availability == EContributionAvailability::Available;
        }

        [[nodiscard]] inline bool IsValidContributionQuery(const SContributionQuery& query) noexcept
        {
            return (!query.Id || query.Id->get().HasValue()) &&
                   (!query.Kind || query.Kind->get().HasValue()) &&
                   (!query.ContractIdentity || query.ContractIdentity->get().HasValue()) &&
                   (!query.Availability || IsValidContributionAvailability(*query.Availability));
        }

        // Requires a valid query and live contribution associations.
        [[nodiscard]] inline bool MatchesContributionQuery(const SContributionRegistration& entry,
                                                           const SContributionQuery& query) noexcept
        {
            const auto& descriptor = entry.Contribution.Descriptor();

            if ((query.Id && descriptor.Id() != query.Id->get()) ||
                (query.Version &&
                 !information::VersionsEqual(descriptor.Version(), *query.Version)) ||
                (query.Kind && descriptor.Kind() != query.Kind->get()) ||
                (query.Availability && entry.Availability != *query.Availability))
            {
                return false;
            }

            if (query.ContractIdentity || query.ContractVersion)
            {
                const auto contract = entry.Contribution.Contract();

                if (!contract)
                {
                    return false;
                }

                const auto& contractDescriptor = contract->Signature().Descriptor();

                if ((query.ContractIdentity &&
                     contractDescriptor.Id() != query.ContractIdentity->get()) ||
                    (query.ContractVersion &&
                     !information::VersionsEqual(contractDescriptor.Version(),
                                                 *query.ContractVersion)))
                {
                    return false;
                }
            }

            return true;
        }
    } // namespace detail

    // Owns registrations, not the definitions they reference.
    // Requires stable definitions and externally synchronized access.
    class ContributionCatalog final
    {
    public:
        ContributionCatalog() = default;

        ContributionCatalog(const ContributionCatalog&) = delete;
        ContributionCatalog(ContributionCatalog&&) = delete;
        ContributionCatalog& operator=(const ContributionCatalog&) = delete;
        ContributionCatalog& operator=(ContributionCatalog&&) = delete;

        [[nodiscard]] TResult<void>
        Register(ContributionView contribution,
                 EContributionAvailability availability = EContributionAvailability::Unknown)
        {
            if (!detail::IsValidContributionAvailability(availability))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            if (const auto checked = contribution.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            const auto& descriptor = contribution.Descriptor();
            const auto index = FindIndex(descriptor.Id(), descriptor.Version());

            if (!index)
            {
                return std::unexpected(index.error());
            }

            if (*index)
            {
                return std::unexpected(make_error_code(EErrorCode::AlreadyExists));
            }

            Entries_.push_back({contribution, availability});

            return {};
        }

        [[nodiscard]] TResult<SContributionRegistration> Find(const information::ContributionId& id,
                                                              SVersion version) const noexcept
        {
            const auto index = FindIndex(id, version);

            if (!index)
            {
                return std::unexpected(index.error());
            }

            if (!*index)
            {
                return std::unexpected(make_error_code(EErrorCode::NotFound));
            }

            const auto& entry = Entries_[**index];

            if (const auto checked = entry.Contribution.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return entry;
        }

        [[nodiscard]] TResult<void> Remove(const information::ContributionId& id,
                                           SVersion version) noexcept
        {
            const auto index = FindIndex(id, version);

            if (!index)
            {
                return std::unexpected(index.error());
            }

            if (!*index)
            {
                return std::unexpected(make_error_code(EErrorCode::NotFound));
            }

            const std::size_t position = **index;

            if (position >= Entries_.size())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            for (std::size_t i = position + 1; i < Entries_.size(); ++i)
            {
                Entries_[i - 1] = Entries_[i];
            }

            Entries_.pop_back();

            return {};
        }

        [[nodiscard]] TResult<void> SetAvailability(const information::ContributionId& id,
                                                    SVersion version,
                                                    EContributionAvailability availability) noexcept
        {
            if (!detail::IsValidContributionAvailability(availability))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            const auto index = FindIndex(id, version);

            if (!index)
            {
                return std::unexpected(index.error());
            }

            if (!*index)
            {
                return std::unexpected(make_error_code(EErrorCode::NotFound));
            }

            auto& entry = Entries_[**index];

            if (const auto checked = entry.Contribution.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            entry.Availability = availability;

            return {};
        }

        [[nodiscard]] TResult<std::vector<SContributionRegistration>>
        Discover(const SContributionQuery& query = {}) const
        {
            if (!detail::IsValidContributionQuery(query))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            std::vector<SContributionRegistration> matches;

            for (const auto& entry : Entries_)
            {
                if (const auto checked = entry.Contribution.CheckAssociations(); !checked)
                {
                    return std::unexpected(checked.error());
                }

                if (detail::MatchesContributionQuery(entry, query))
                {
                    matches.push_back(entry);
                }
            }

            return matches;
        }

        // Successful mutation invalidates previously obtained enumeration views.
        [[nodiscard]] std::span<const SContributionRegistration> Entries() const& noexcept
        {
            return Entries_;
        }

        std::span<const SContributionRegistration> Entries() const&& = delete;

    private:
        [[nodiscard]] TResult<std::optional<std::size_t>>
        FindIndex(const information::ContributionId& id, SVersion version) const noexcept
        {
            if (!id.HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            std::optional<std::size_t> index;

            for (std::size_t i = 0; i < Entries_.size(); ++i)
            {
                const auto& descriptor = Entries_[i].Contribution.Descriptor();

                if (!descriptor.HasValue())
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }

                if (descriptor.Id() == id &&
                    information::VersionsEqual(descriptor.Version(), version))
                {
                    index = i;
                }
            }

            return index;
        }

        std::vector<SContributionRegistration> Entries_;
    };
} // namespace ue::contributions
