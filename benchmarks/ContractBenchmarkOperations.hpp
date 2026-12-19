#pragma once

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/foundation/Result.hpp>

namespace ue::benchmarks
{
    [[nodiscard]] TResult<void> ValidateNumber(const int& number);

    [[nodiscard]] TResult<void> CheckRange(const contract::SConditionContext& context);

    [[nodiscard]] TResult<void> CheckLength(const contract::SConditionContext& context);

    [[nodiscard]] TResult<void> ValidateNativeBefore(int start, int end);

    [[nodiscard]] TResult<void> ValidateNativeAfter(int start, int end, int length);

    [[nodiscard]] TResult<contract::SPropertyAssessment>
    AssessRange(const contract::ContractDescriptor& descriptor,
                const contract::ContractProperty& property);

    [[nodiscard]] TResult<contract::ContractView>
    ComposeContract(const contract::ContractSignature& signature,
                    contract::SContractFacets facets) noexcept;

    [[nodiscard]] TResult<void> CheckContractAssociations(contract::ContractView view) noexcept;

    [[nodiscard]] TResult<void> CheckContractInputs(const contract::ContractSignature& signature,
                                                    contract::ArgumentSequenceView inputs) noexcept;

    [[nodiscard]] TResult<void> ValidateContractBefore(contract::ContractView view,
                                                       contract::ArgumentSequenceView inputs);

    [[nodiscard]] TResult<void> ValidateContractAfter(contract::ContractView view,
                                                      contract::ArgumentSequenceView inputs,
                                                      contract::ArgumentSequenceView outputs);

    [[nodiscard]] TResult<void> CheckContractProperties(contract::ContractView view);
} // namespace ue::benchmarks
