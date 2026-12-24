#pragma once

#include <ue/foundation/Result.hpp>

#include <compare>
#include <expected>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace ue::information
{
    namespace detail
    {
        [[nodiscard]] constexpr bool IsCanonicalQualifiedId(std::string_view text) noexcept
        {
            bool segmentStart = true;
            bool qualified = false;

            for (const char character : text)
            {
                const bool letter = character >= 'a' && character <= 'z';
                const bool digit = character >= '0' && character <= '9';

                if (segmentStart)
                {
                    if (!letter)
                    {
                        return false;
                    }

                    segmentStart = false;
                }
                else if (character == '.')
                {
                    qualified = true;
                    segmentStart = true;
                }
                else if (!letter && !digit && character != '_')
                {
                    return false;
                }
            }

            return qualified && !segmentStart;
        }

        struct SSemanticTypeIdTag;
        struct SRepresentationIdTag;
        struct SConversionIdTag;
        struct SContractIdTag;
        struct SContractPropertyIdTag;
        struct SContributionIdTag;
        struct SExtensionIdTag;
        struct SContributionKindIdTag;
        struct SExtensionPointIdTag;

        template <typename TagType> class TQualifiedId final
        {
        public:
            TQualifiedId() noexcept = default;

            TQualifiedId(const TQualifiedId&) = default;
            TQualifiedId& operator=(const TQualifiedId&) = default;

            TQualifiedId(TQualifiedId&& other) noexcept : Text_(std::move(other.Text_))
            {
                other.Text_.clear();
            }

            TQualifiedId& operator=(TQualifiedId&& other) noexcept
            {
                if (this != &other)
                {
                    Text_ = std::move(other.Text_);
                    other.Text_.clear();
                }

                return *this;
            }

            [[nodiscard]] static TResult<TQualifiedId> Parse(std::string_view text)
            {
                if (!IsCanonicalQualifiedId(text))
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                return TQualifiedId{text};
            }

            [[nodiscard]] bool HasValue() const noexcept
            {
                return !Text_.empty();
            }

            [[nodiscard]] std::string_view Text() const& noexcept
            {
                return Text_;
            }

            std::string_view Text() const&& = delete;

            std::strong_ordering operator<=>(const TQualifiedId&) const noexcept = default;

        private:
            explicit TQualifiedId(std::string_view text) : Text_(text)
            {
            }

            std::string Text_;
        };
    } // namespace detail

    using SemanticTypeId = detail::TQualifiedId<detail::SSemanticTypeIdTag>;

    using RepresentationId = detail::TQualifiedId<detail::SRepresentationIdTag>;

    using ConversionId = detail::TQualifiedId<detail::SConversionIdTag>;

    using ContractId = detail::TQualifiedId<detail::SContractIdTag>;

    using ContractPropertyId = detail::TQualifiedId<detail::SContractPropertyIdTag>;

    using ContributionId = detail::TQualifiedId<detail::SContributionIdTag>;

    using ExtensionId = detail::TQualifiedId<detail::SExtensionIdTag>;

    using ContributionKindId = detail::TQualifiedId<detail::SContributionKindIdTag>;

    using ExtensionPointId = detail::TQualifiedId<detail::SExtensionPointIdTag>;
} // namespace ue::information
