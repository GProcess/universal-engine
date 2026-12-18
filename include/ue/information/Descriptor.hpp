#pragma once

#include <ue/Version.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>

#include <expected>
#include <system_error>
#include <utility>

namespace ue::information
{
    class SemanticTypeDescriptor final
    {
    public:
        SemanticTypeDescriptor(const SemanticTypeDescriptor&) = default;
        SemanticTypeDescriptor(SemanticTypeDescriptor&&) noexcept = default;

        SemanticTypeDescriptor& operator=(const SemanticTypeDescriptor&) = delete;
        SemanticTypeDescriptor& operator=(SemanticTypeDescriptor&&) = delete;

        [[nodiscard]] static TResult<SemanticTypeDescriptor> Create(SemanticTypeId id,
                                                                    SVersion version)
        {
            if (!id.HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return SemanticTypeDescriptor{std::move(id), version};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Id_.HasValue();
        }

        [[nodiscard]] const SemanticTypeId& Id() const& noexcept
        {
            return Id_;
        }

        const SemanticTypeId& Id() const&& = delete;

        [[nodiscard]] SVersion Version() const noexcept
        {
            return Version_;
        }

    private:
        SemanticTypeDescriptor(SemanticTypeId id, SVersion version) noexcept
            : Id_(std::move(id)), Version_(version)
        {
        }

        SemanticTypeId Id_;
        SVersion Version_;
    };

    class RepresentationDescriptor final
    {
    public:
        RepresentationDescriptor(const RepresentationDescriptor&) = default;
        RepresentationDescriptor(RepresentationDescriptor&&) noexcept = default;

        RepresentationDescriptor& operator=(const RepresentationDescriptor&) = delete;
        RepresentationDescriptor& operator=(RepresentationDescriptor&&) = delete;

        [[nodiscard]] static TResult<RepresentationDescriptor>
        Create(RepresentationId id, SVersion version, const SemanticTypeDescriptor& semanticType)
        {
            if (!id.HasValue() || !semanticType.HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return RepresentationDescriptor{std::move(id), version, semanticType.Id(),
                                            semanticType.Version()};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Id_.HasValue() && SemanticId_.HasValue();
        }

        [[nodiscard]] const RepresentationId& Id() const& noexcept
        {
            return Id_;
        }

        const RepresentationId& Id() const&& = delete;

        [[nodiscard]] SVersion Version() const noexcept
        {
            return Version_;
        }

        [[nodiscard]] const SemanticTypeId& SemanticId() const& noexcept
        {
            return SemanticId_;
        }

        const SemanticTypeId& SemanticId() const&& = delete;

        [[nodiscard]] SVersion SemanticVersion() const noexcept
        {
            return SemanticVersion_;
        }

    private:
        RepresentationDescriptor(RepresentationId id, SVersion version, SemanticTypeId semanticId,
                                 SVersion semanticVersion) noexcept
            : Id_(std::move(id)), Version_(version), SemanticId_(std::move(semanticId)),
              SemanticVersion_(semanticVersion)
        {
        }

        RepresentationId Id_;
        SVersion Version_;

        SemanticTypeId SemanticId_;
        SVersion SemanticVersion_;
    };
} // namespace ue::information
