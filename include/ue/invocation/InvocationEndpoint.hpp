#pragma once

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractCompatibility.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/ValueView.hpp>

#include <expected>
#include <span>
#include <system_error>

namespace ue::invocation
{
    class InvocationOutputWriter;

    using InvocationOperation = TResult<void> (*)(information::ValueView,
                                                  contract::ArgumentSequenceView,
                                                  InvocationOutputWriter&);

    // Borrows native code, contribution definitions and optional read-only state.
    // Association does not establish trust, availability, admission or authority.
    class InvocationEndpoint final
    {
    public:
        InvocationEndpoint(const InvocationEndpoint&) noexcept = default;
        InvocationEndpoint(InvocationEndpoint&&) noexcept = default;

        InvocationEndpoint& operator=(const InvocationEndpoint&) = delete;
        InvocationEndpoint& operator=(InvocationEndpoint&&) = delete;

        [[nodiscard]] static TResult<InvocationEndpoint>
        Create(contributions::ContributionView contribution, InvocationOperation operation,
               information::ValueView state = {}) noexcept
        {
            if (operation == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            const InvocationEndpoint endpoint{contribution, operation, state};

            if (const auto checked = endpoint.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return endpoint;
        }

        [[nodiscard]] contributions::ContributionView Contribution() const noexcept
        {
            return Contribution_;
        }

        [[nodiscard]] InvocationOperation Operation() const noexcept
        {
            return Operation_;
        }

        [[nodiscard]] information::ValueView State() const noexcept
        {
            return State_;
        }

        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            if (const auto checked = Contribution_.CheckAssociations(); !checked)
            {
                return checked;
            }

            const auto offered = Contribution_.Contract();

            if (!offered)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            const auto checked = contract::CompareContracts(*offered, *offered);

            if (!checked)
            {
                return std::unexpected(checked.error());
            }

            return {};
        }

        [[nodiscard]] TResult<void>
        CheckBinding(const contributions::ContributionBinding& binding) const noexcept
        {
            if (const auto checked = binding.CheckAssociations(); !checked)
            {
                return checked;
            }

            if (const auto checked = CheckAssociations(); !checked)
            {
                return checked;
            }

            const auto selected = binding.Contribution();
            const auto offered = selected.Contract();
            const auto associated = Contribution_.Contract();

            if (&selected.Descriptor() != &Contribution_.Descriptor() ||
                &offered->Signature() != &associated->Signature() ||
                offered->Conditions() != associated->Conditions() ||
                offered->Declarations() != associated->Declarations())
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            return {};
        }

    private:
        InvocationEndpoint(contributions::ContributionView contribution,
                           InvocationOperation operation, information::ValueView state) noexcept
            : Contribution_(contribution), Operation_(operation), State_(state)
        {
        }

        contributions::ContributionView Contribution_;
        InvocationOperation Operation_;
        information::ValueView State_;
    };

    // Optional scoped lookup only. No resolution, admission or business callback.
    // The returned endpoint borrows the same definitions and state as the source.
    [[nodiscard]] inline TResult<InvocationEndpoint>
    FindInvocationEndpoint(const contributions::ContributionBinding& binding,
                           std::span<const InvocationEndpoint> endpoints) noexcept
    {
        if (const auto checked = binding.CheckAssociations(); !checked)
        {
            return std::unexpected(checked.error());
        }

        const InvocationEndpoint* match = nullptr;
        bool ambiguous = false;

        for (const auto& endpoint : endpoints)
        {
            const auto checked = endpoint.CheckBinding(binding);

            if (!checked)
            {
                if (checked.error() == std::make_error_code(std::errc::operation_not_supported))
                {
                    continue;
                }

                return std::unexpected(checked.error());
            }

            ambiguous = ambiguous || match != nullptr;
            match = &endpoint;
        }

        if (ambiguous)
        {
            return std::unexpected(make_error_code(EErrorCode::Ambiguous));
        }

        if (match == nullptr)
        {
            return std::unexpected(make_error_code(EErrorCode::NotFound));
        }

        return *match;
    }

    using InvocationAdmissionOperation =
        TResult<void> (*)(const contributions::ContributionBinding&, const InvocationEndpoint&,
                          contract::ArgumentSequenceView, contract::SArgumentValidationPolicy);

    // Initial trusted-native admission only. Does not execute the callable,
    // assess mandatory guarantees or establish effective authority.
    [[nodiscard]] inline TResult<void> CheckInvocationAdmission(
        const contributions::ContributionBinding& binding, const InvocationEndpoint& endpoint,
        contract::ArgumentSequenceView inputs, InvocationAdmissionOperation admit = nullptr,
        contract::SArgumentValidationPolicy policy = {})
    {
        if (const auto checked = endpoint.CheckBinding(binding); !checked)
        {
            return checked;
        }

        const auto requested = binding.RequestedContract();
        const auto* declarations = requested.Declarations();

        if (declarations == nullptr ||
            declarations->Coverage().Effects != contract::EDeclarationCoverage::Complete ||
            declarations->Coverage().Authority != contract::EDeclarationCoverage::Complete)
        {
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        for (const auto& property : declarations->Properties())
        {
            if (property.Kind() == contract::EContractPropertyKind::Effect ||
                property.Kind() == contract::EContractPropertyKind::AuthorityRequirement)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }
        }

        if (const auto checked = contract::CheckInputs(requested.Signature(), inputs, policy);
            !checked)
        {
            return checked;
        }

        if (admit == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        const auto admitted = admit(binding, endpoint, inputs, policy);

        if (!admitted && !admitted.error())
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        return admitted;
    }
} // namespace ue::invocation
