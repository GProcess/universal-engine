#pragma once

#include <ue/boundary/LocalEndpoint.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ue::benchmarks::boundary_workload
{
    using Scalar = std::array<std::byte, 8>;
    using Packet = std::array<std::byte, 81>;

    void ReferenceEncodeScalar(std::uint64_t value, Scalar& output) noexcept;
    std::uint64_t ReferenceDecodeScalar(const Scalar& input) noexcept;
    void EngineEncodeScalar(std::uint64_t value, Scalar& output) noexcept;
    std::uint64_t EngineDecodeScalar(const Scalar& input) noexcept;
    bool ReferenceEncodeFrame(std::uint64_t value, Packet& output) noexcept;
    std::optional<std::uint64_t> ReferenceDecodeFrame(const Packet& input) noexcept;
    bool EngineEncodeFrame(std::uint64_t value, Packet& output) noexcept;
    std::optional<std::uint64_t> EngineDecodeFrame(const Packet& input) noexcept;

    boundary::SLocalTransferProgress ReferenceWrite(boundary::LocalEndpoint& endpoint,
                                                    std::span<const std::byte> input,
                                                    execution::OptionalDeadline deadline) noexcept;
    boundary::SLocalTransferProgress ReferenceRead(boundary::LocalEndpoint& endpoint,
                                                   std::span<std::byte> output,
                                                   execution::OptionalDeadline deadline) noexcept;
} // namespace ue::benchmarks::boundary_workload
