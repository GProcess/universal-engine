#pragma once

#include "Foreground.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

namespace ue::host
{
    enum class EControl : std::uint8_t
    {
        None = 0,
        Status = 1,
        Drain = 2,
        Stop = 3
    };

    // One immutable operation per pairing. Revocation and the final effect
    // share a lock. Control never borrows the active work context.
    class ControlGate final
    {
    public:
        ControlGate(ForegroundHost& host, EControl grant,
                    std::chrono::steady_clock::time_point deadline)
            : Host_(host), Grant_(grant), Deadline_(deadline)
        {
        }
        void Revoke();
        [[nodiscard]] bool Allows(EControl operation) const;
        [[nodiscard]] std::optional<std::uint64_t> Apply(EControl operation, std::uint64_t input);

    private:
        ForegroundHost& Host_;
        EControl Grant_;
        const std::chrono::steady_clock::time_point Deadline_;
        mutable std::mutex Mutex_;
    };

    // Only for the trusted LaunchWithEndpoint bootstrap, never a public socket.
    [[nodiscard]] bool
    RunLocalControl(bool server, std::basic_string_view<std::filesystem::path::value_type> token);
} // namespace ue::host
