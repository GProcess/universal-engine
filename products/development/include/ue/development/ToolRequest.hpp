#pragma once

#include <ue/execution/Temporal.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ue::development
{
    inline constexpr std::size_t MaximumRetainedOutput = 1024 * 1024;
    inline constexpr std::size_t MaximumObservedOutput = 16 * 1024 * 1024;

    struct SToolEnvironmentEntry
    {
        std::string Name;
        std::string Value;
    };

    struct SExecutableEvidence
    {
        std::array<std::uint64_t, 3> Identity{};
        std::array<std::byte, 32> Digest{};
        std::uint64_t Size = 0;
        bool operator==(const SExecutableEvidence&) const = default;
    };

    struct SToolDescriptor
    {
        std::string Id;
        std::filesystem::path Executable;
        std::string Version;
        std::string Provenance;
        SExecutableEvidence Expected;
        std::vector<std::string> Permissions;
    };

    struct SStreamLimits
    {
        std::size_t Retain = 0;
        std::size_t Observe = 0;
        [[nodiscard]] bool Valid() const noexcept
        {
            return Retain <= MaximumRetainedOutput && Retain <= Observe &&
                   Observe <= MaximumObservedOutput;
        }
    };

    struct SToolRequest
    {
        SToolDescriptor Tool;
        std::filesystem::path WorkingDirectory;
        std::vector<std::string> Arguments;
        std::vector<SToolEnvironmentEntry> Environment;
        std::uint64_t WorkspaceIncarnation = 0;
        std::string Effect;
        execution::Deadline Deadline{};
        execution::MonotonicDuration CleanupWait{};
        std::uint32_t ProcessLimit = 0;
        SStreamLimits Stdout;
        SStreamLimits Stderr;
    };

    enum class EToolAdmissionPhase
    {
        Preparation,
        Launch
    };

    // Trusted host policy, not an ordinary caller-supplied authorization.
    // Synchronous and non-reentrant. The host maintains the stable trusted
    // namespace, loader and dependency trust for the entire operation.
    using ToolAdmissionCheck = bool (*)(void*, const SToolRequest&, EToolAdmissionPhase) noexcept;

    struct SToolPolicy
    {
        void* Context = nullptr;
        ToolAdmissionCheck Trust = nullptr;
        ToolAdmissionCheck Environment = nullptr;
        ToolAdmissionCheck Authorize = nullptr;
    };
} // namespace ue::development
