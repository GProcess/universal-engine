#pragma once

#include "CompositionSelection.hpp"

#include <ue/composition/CompositionDefinition.hpp>

#include <array>
#include <memory>

namespace ue::host
{
    // Signature and declaration owners must not move once associated.
    struct SCompiledContract
    {
        explicit SCompiledContract(contract::ContractSignature signature)
            : Signature(std::move(signature))
        {
        }

        SCompiledContract(const SCompiledContract&) = delete;
        SCompiledContract& operator=(const SCompiledContract&) = delete;

        contract::ContractSignature Signature;
        std::optional<contract::ContractDeclarations> Declarations;
        std::optional<contract::ContractView> View;
    };

    struct SCompiledDefinition
    {
        std::unique_ptr<SCompiledContract> Interface;
        std::optional<composition::CompositionDefinition> Graph;
        // A reusable sequence can also serve as a loop body with explicit
        // output-to-next-state mapping. Keep one stable variant per sequence.
        std::unique_ptr<SCompiledContract> StateInterface;
        std::optional<composition::CompositionDefinition> StateGraph;
        std::unique_ptr<SCompiledContract> PredicateInterface;
        std::optional<composition::CompositionDefinition> PredicateGraph;
    };

    struct SCompiledStructure
    {
        SCompiledStructure() = default;
        SCompiledStructure(const SCompiledStructure&) = delete;
        SCompiledStructure& operator=(const SCompiledStructure&) = delete;
        ~SCompiledStructure()
        {
            // Parents are compiled after children, hence destroyed first.
            while (!Owners.empty())
                Owners.pop_back();
        }

        std::unique_ptr<information::NativeRepresentation> Boolean;
        std::vector<std::unique_ptr<SCompiledDefinition>> Owners;
        std::array<const SCompiledDefinition*, MaximumDefinitions> Definitions{};
        std::size_t Entry = 0;
    };

    // Passive M07 graph construction. Borrowed deployment contracts and the
    // canonical representation must outlive the resulting structure.
    // No executable binding, policy callback, authority or load is created.
    [[nodiscard]] TResult<std::unique_ptr<SCompiledStructure>>
    CompileCompositionStructure(const SCompositionPlan& plan, const SPlanSelection& selection,
                                const SDeadline* deadline = nullptr) noexcept;
} // namespace ue::host
