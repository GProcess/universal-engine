#pragma once

#include "Checkpoint.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace ue::host::checkpoint
{
    // One fixed example input and one workload version. Changing their
    // semantics requires new identifiers even if the record layout stays fixed.
    inline constexpr std::uint32_t Schema = 2;
    inline constexpr std::uint32_t Workload = 1;
    inline constexpr std::uint32_t Input = 1;
    inline constexpr std::uint32_t Contributions = 64;
    using Record = std::array<unsigned char, 40>;

    constexpr void Put(Record& bytes, std::size_t offset, std::uint32_t value)
    {
        for (unsigned i = 0; i < 4; ++i)
            bytes[offset + i] = static_cast<unsigned char>(value >> (8 * i));
    }

    constexpr std::uint32_t Get(const Record& bytes, std::size_t offset)
    {
        std::uint32_t result = 0;
        for (unsigned i = 0; i < 4; ++i)
            result |= static_cast<std::uint32_t>(bytes[offset + i]) << (8 * i);
        return result;
    }

    // CRC-32/ISO-HDLC detects accidental damage. It provides no authority.
    constexpr std::uint32_t Checksum(const Record& bytes)
    {
        std::uint32_t crc = 0xffffffffU;
        for (std::size_t i = 0; i < 36; ++i)
        {
            crc ^= bytes[i];
            for (unsigned bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((crc & 1U) ? 0xedb88320U : 0U);
        }
        return ~crc;
    }

    constexpr Record Encode(const SCheckpoint& state)
    {
        Record bytes{'U', 'E', 'C', 'P'};
        Put(bytes, 4, Schema);
        Put(bytes, 8, Workload);
        Put(bytes, 12, Input);
        Put(bytes, 16, Contributions);
        Put(bytes, 20, CheckCount);
        Put(bytes, 24, state.Next);
        Put(bytes, 28, state.Generation);
        Put(bytes, 36, Checksum(bytes));
        return bytes;
    }

    constexpr std::optional<SCheckpoint> Decode(const Record& bytes)
    {
        const auto schema = Get(bytes, 4);
        const auto next = Get(bytes, 24);
        if (Get(bytes, 0) != 0x50434555U || (schema != 1 && schema != Schema) ||
            Get(bytes, 8) != Workload || Get(bytes, 12) != Input ||
            Get(bytes, 16) != Contributions || Get(bytes, 20) != CheckCount || next > CheckCount ||
            Get(bytes, 32) != 0 || Get(bytes, 36) != Checksum(bytes))
            return std::nullopt;

        // The schema 1 fixture reserved the generation field. Its completed
        // count maps exactly to the next zero-based check in this workload.
        if (schema == 1)
        {
            if (Get(bytes, 28) != 0)
                return std::nullopt;
            return SCheckpoint{1, next, next + 1};
        }
        const auto generation = Get(bytes, 28);
        if (generation != next + 1)
            return std::nullopt;
        return SCheckpoint{Schema, next, generation};
    }
} // namespace ue::host::checkpoint
