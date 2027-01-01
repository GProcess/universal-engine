#pragma once

#include <ue/development/Project.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ue::development
{
    namespace detail
    {
        class WorkspaceToolAccess;
    }

    enum class EWorkspaceRole
    {
        Source,
        Work,
        Output
    };

    enum class EWorkspaceEffect
    {
        Read,
        Create
    };

    using WorkspaceRoots = std::array<std::filesystem::path, 3>;
    using WorkspaceFileIdentity = std::array<std::uint64_t, 3>;

    struct SWorkspaceRequest
    {
        std::uint64_t Incarnation;
        EWorkspaceRole Role;
        EWorkspaceEffect Effect;
        std::string_view RelativePath;
        std::size_t ByteBudget;
    };

    // Host-owned context must outlive the workspace. Callbacks are synchronous,
    // non-reentrant and must not mutate the checked namespace. The environment
    // attestation covers trusted ancestry, stable mounts, ACLs and exclusive
    // ownership of staging directories; it is not itself a native proof.
    struct SWorkspacePolicy
    {
        void* Context = nullptr;
        bool (*Environment)(void*, std::uint64_t, const WorkspaceRoots&) noexcept = nullptr;
        bool (*Authorize)(void*, const SWorkspaceRequest&) noexcept = nullptr;
    };

    enum class ECreatePhase
    {
        NotStarted,
        Completed,
        Incomplete
    };

    enum class ECleanupStatus
    {
        NotNeeded,
        HostReviewRequired
    };

    struct SCreateOutcome
    {
        ECreatePhase Phase = ECreatePhase::NotStarted;
        ECleanupStatus Cleanup = ECleanupStatus::NotNeeded;
        std::error_code Error;
        std::uint64_t Incarnation = 0;
        EWorkspaceRole Role = EWorkspaceRole::Work;
        std::string RelativePath;
        WorkspaceFileIdentity Identity{};
        bool IdentityKnown = false;
        std::size_t BytesWritten = 0;
    };

    // Trusted-local profile, single-threaded or externally synchronized.
    // No sandbox, automatic deletion, overwrite or durability guarantee.
    // An incomplete creation refuses further operations on this incarnation;
    // the host must review staging and explicitly admit a fresh workspace.
    class Workspace final
    {
    public:
        Workspace(const Workspace&) = delete;
        Workspace& operator=(const Workspace&) = delete;
        Workspace(Workspace&&) noexcept;
        Workspace& operator=(Workspace&&) noexcept;
        ~Workspace();

        [[nodiscard]] static TResult<Workspace>
        Open(ProjectDefinition project, WorkspaceRoots roots, SWorkspacePolicy policy) noexcept;
        [[nodiscard]] std::uint64_t Incarnation() const noexcept;
        [[nodiscard]] TResult<std::vector<std::byte>>
        Read(EWorkspaceRole role, const ProjectRelativePath& path, std::size_t byteBudget) noexcept;
        [[nodiscard]] SCreateOutcome Create(EWorkspaceRole role, const ProjectRelativePath& path,
                                            std::span<const std::byte> bytes,
                                            std::size_t byteBudget) noexcept;

    private:
        friend class detail::WorkspaceToolAccess;
        struct SState;
        explicit Workspace(std::unique_ptr<SState> state) noexcept;
        std::unique_ptr<SState> State_;
    };
} // namespace ue::development
