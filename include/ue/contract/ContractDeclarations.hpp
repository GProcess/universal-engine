#pragma once

#include <ue/contract/ContractDescriptor.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>

#include <cstddef>
#include <expected>
#include <functional>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::contract
{
    enum class EContractPropertyKind
    {
        Effect,
        AuthorityRequirement,
        Guarantee
    };

    enum class EPropertyRequirement
    {
        Descriptive,
        RequireSupport,
        RequireVerification,
        RequireEnforcement,
        RequireVerificationAndEnforcement
    };

    enum class EDeclarationCoverage
    {
        Unspecified,
        Partial,
        Complete
    };

    struct SContractDeclarationCoverage
    {
        EDeclarationCoverage Effects = EDeclarationCoverage::Unspecified;
        EDeclarationCoverage Authority = EDeclarationCoverage::Unspecified;
    };

    struct SPropertyAssessment
    {
        bool Supported = false;
        bool Verified = false;
        bool Enforced = false;
    };

    class ContractProperty final
    {
    public:
        ContractProperty(const ContractProperty&) = default;
        ContractProperty(ContractProperty&&) noexcept = default;

        ContractProperty& operator=(const ContractProperty&) = delete;
        ContractProperty& operator=(ContractProperty&&) = delete;

        [[nodiscard]] static TResult<ContractProperty>
        Create(information::ContractPropertyId id, EContractPropertyKind kind,
               EPropertyRequirement requirement = EPropertyRequirement::Descriptive)
        {
            if (!id.HasValue() || (kind != EContractPropertyKind::Effect &&
                                   kind != EContractPropertyKind::AuthorityRequirement &&
                                   kind != EContractPropertyKind::Guarantee))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            switch (requirement)
            {
            case EPropertyRequirement::Descriptive:
            case EPropertyRequirement::RequireSupport:
            case EPropertyRequirement::RequireVerification:
            case EPropertyRequirement::RequireEnforcement:
            case EPropertyRequirement::RequireVerificationAndEnforcement:
                return ContractProperty{std::move(id), kind, requirement};
            }

            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Id_.HasValue();
        }

        [[nodiscard]] const information::ContractPropertyId& Id() const& noexcept
        {
            return Id_;
        }

        const information::ContractPropertyId& Id() const&& = delete;

        [[nodiscard]] EContractPropertyKind Kind() const noexcept
        {
            return Kind_;
        }

        [[nodiscard]] EPropertyRequirement Requirement() const noexcept
        {
            return Requirement_;
        }

    private:
        ContractProperty(information::ContractPropertyId id, EContractPropertyKind kind,
                         EPropertyRequirement requirement) noexcept
            : Id_(std::move(id)), Kind_(kind), Requirement_(requirement)
        {
        }

        information::ContractPropertyId Id_;
        EContractPropertyKind Kind_;
        EPropertyRequirement Requirement_;
    };

    using PropertyAssessmentOperation = TResult<SPropertyAssessment> (*)(const ContractDescriptor&,
                                                                         const ContractProperty&);

    class ContractDeclarations final
    {
    public:
        ContractDeclarations(const ContractDeclarations&) = default;

        ContractDeclarations(ContractDeclarations&& other) noexcept
            : Descriptor_(std::exchange(other.Descriptor_, nullptr)),
              Properties_(std::move(other.Properties_)),
              Coverage_(std::exchange(other.Coverage_, SContractDeclarationCoverage{}))
        {
        }

        ContractDeclarations& operator=(const ContractDeclarations&) = delete;
        ContractDeclarations& operator=(ContractDeclarations&&) = delete;

        [[nodiscard]] static TResult<ContractDeclarations>
        Create(std::reference_wrapper<const ContractDescriptor> descriptor,
               std::vector<ContractProperty> properties, SContractDeclarationCoverage coverage = {})
        {
            if (!descriptor.get().HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            bool hasEffects = false;
            bool hasAuthority = false;

            for (std::size_t i = 0; i < properties.size(); ++i)
            {
                const auto& property = properties[i];

                if (!property.HasValue())
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                for (std::size_t j = 0; j < i; ++j)
                {
                    if (properties[j].Kind() == property.Kind() &&
                        properties[j].Id() == property.Id())
                    {
                        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                    }
                }

                hasEffects = hasEffects || property.Kind() == EContractPropertyKind::Effect;
                hasAuthority =
                    hasAuthority || property.Kind() == EContractPropertyKind::AuthorityRequirement;
            }

            if (!IsCoverageValid(coverage.Effects, hasEffects) ||
                !IsCoverageValid(coverage.Authority, hasAuthority))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return ContractDeclarations{descriptor.get(), std::move(properties), coverage};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Descriptor_ != nullptr;
        }

        [[nodiscard]] const ContractDescriptor* Descriptor() const noexcept
        {
            return Descriptor_;
        }

        [[nodiscard]] SContractDeclarationCoverage Coverage() const noexcept
        {
            return Coverage_;
        }

        [[nodiscard]] std::span<const ContractProperty> Properties() const& noexcept
        {
            if (!HasValue())
            {
                return {};
            }

            return Properties_;
        }

        std::span<const ContractProperty> Properties() const&& = delete;

        [[nodiscard]] const ContractProperty*
        Find(EContractPropertyKind kind, const information::ContractPropertyId& id) const& noexcept
        {
            for (const auto& property : Properties())
            {
                if (property.Kind() == kind && property.Id() == id)
                {
                    return &property;
                }
            }

            return nullptr;
        }

        const ContractProperty* Find(EContractPropertyKind,
                                     const information::ContractPropertyId&) const&& = delete;

        // Distinguishes an unsatisfied requirement from an assessment error.
        template <typename AssessmentType>
        [[nodiscard]] TResult<bool> AssessMandatoryProperties(AssessmentType&& assess) const
        {
            if (!HasValue() || !Descriptor_->HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            for (const auto& property : Properties_)
            {
                if (property.Requirement() == EPropertyRequirement::Descriptive)
                {
                    continue;
                }

                const TResult<SPropertyAssessment> assessment = assess(*Descriptor_, property);

                if (!assessment)
                {
                    return std::unexpected(assessment.error());
                }

                if (!Satisfies(property.Requirement(), *assessment))
                {
                    return false;
                }
            }

            return true;
        }

        [[nodiscard]] TResult<void>
        CheckMandatoryProperties(PropertyAssessmentOperation assess = nullptr) const
        {
            const auto satisfied = AssessMandatoryProperties(
                [assess](const ContractDescriptor& descriptor,
                         const ContractProperty& property) -> TResult<SPropertyAssessment>
                {
                    if (assess == nullptr)
                    {
                        return SPropertyAssessment{};
                    }

                    return assess(descriptor, property);
                });

            if (!satisfied)
            {
                return std::unexpected(satisfied.error());
            }

            if (!*satisfied)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            return {};
        }

    private:
        [[nodiscard]] static bool IsCoverageValid(EDeclarationCoverage coverage,
                                                  bool hasProperties) noexcept
        {
            switch (coverage)
            {
            case EDeclarationCoverage::Unspecified:
                return !hasProperties;
            case EDeclarationCoverage::Partial:
                return hasProperties;
            case EDeclarationCoverage::Complete:
                return true;
            }

            return false;
        }

        [[nodiscard]] static bool Satisfies(EPropertyRequirement requirement,
                                            SPropertyAssessment assessment) noexcept
        {
            if (!assessment.Supported)
            {
                return false;
            }

            switch (requirement)
            {
            case EPropertyRequirement::Descriptive:
            case EPropertyRequirement::RequireSupport:
                return true;
            case EPropertyRequirement::RequireVerification:
                return assessment.Verified;
            case EPropertyRequirement::RequireEnforcement:
                return assessment.Enforced;
            case EPropertyRequirement::RequireVerificationAndEnforcement:
                return assessment.Verified && assessment.Enforced;
            }

            return false;
        }

        ContractDeclarations(const ContractDescriptor& descriptor,
                             std::vector<ContractProperty> properties,
                             SContractDeclarationCoverage coverage) noexcept
            : Descriptor_(&descriptor), Properties_(std::move(properties)), Coverage_(coverage)
        {
        }

        const ContractDescriptor* Descriptor_;
        std::vector<ContractProperty> Properties_;
        SContractDeclarationCoverage Coverage_;
    };
} // namespace ue::contract
