#pragma once

#include "../examples/sdk-consumer/CompositionFixture.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace ue::benchmarks::composition
{
    struct SChain
    {
        SChain(std::size_t count, contract::ContractView operation);

        std::vector<std::string> Names;
        std::vector<ue::composition::SNodeSpec> Nodes;
        std::vector<ue::composition::SConnectionSpec> Connections;
    };

    [[nodiscard]] bool CheckReference(const SChain& chain, contract::ContractView interface,
                                      contract::ContractView operation) noexcept;

    [[nodiscard]] bool CheckDefinition(const SChain& chain, contract::ContractView interface);
} // namespace ue::benchmarks::composition
