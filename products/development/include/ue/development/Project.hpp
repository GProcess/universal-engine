#pragma once

#include <ue/Version.hpp>
#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ue::development
{
    inline constexpr std::size_t MaximumProjectBytes = 64 * 1024;
    inline constexpr std::size_t MaximumProjectPaths = 256;

    class ProjectId final
    {
    public:
        ProjectId(const ProjectId&) = default;
        ProjectId& operator=(const ProjectId&) = default;
        ProjectId(ProjectId&& other) noexcept;
        ProjectId& operator=(ProjectId&& other) noexcept;
        [[nodiscard]] static TResult<ProjectId> Parse(std::string_view text) noexcept;
        [[nodiscard]] std::string_view Text() const& noexcept;
        std::string_view Text() const&& = delete;

    private:
        explicit ProjectId(std::string text) noexcept;
        std::string Text_;
    };

    class ProjectRelativePath final
    {
    public:
        ProjectRelativePath(const ProjectRelativePath&) = default;
        ProjectRelativePath& operator=(const ProjectRelativePath&) = default;
        ProjectRelativePath(ProjectRelativePath&& other) noexcept;
        ProjectRelativePath& operator=(ProjectRelativePath&& other) noexcept;
        [[nodiscard]] static TResult<ProjectRelativePath> Parse(std::string_view text) noexcept;
        [[nodiscard]] std::string_view Text() const& noexcept;
        std::string_view Text() const&& = delete;

    private:
        explicit ProjectRelativePath(std::string text) noexcept;
        std::string Text_;
    };

    class ProjectDefinition final
    {
    public:
        ProjectDefinition(const ProjectDefinition&) = delete;
        ProjectDefinition& operator=(const ProjectDefinition&) = delete;
        ProjectDefinition(ProjectDefinition&&) noexcept = default;
        ProjectDefinition& operator=(ProjectDefinition&&) noexcept = default;

        // Consumes already owned values. Manifest intent never grants authority.
        [[nodiscard]] static TResult<ProjectDefinition>
        Create(ProjectId id, SVersion version, std::vector<ProjectRelativePath> inputs,
               std::vector<ProjectRelativePath> outputs) noexcept;
        [[nodiscard]] bool HasValue() const noexcept;
        [[nodiscard]] const ProjectId& Id() const& noexcept;
        const ProjectId& Id() const&& = delete;
        [[nodiscard]] SVersion Version() const noexcept;
        [[nodiscard]] std::span<const ProjectRelativePath> Inputs() const& noexcept;
        std::span<const ProjectRelativePath> Inputs() const&& = delete;
        [[nodiscard]] std::span<const ProjectRelativePath> Outputs() const& noexcept;
        std::span<const ProjectRelativePath> Outputs() const&& = delete;

    private:
        ProjectDefinition(ProjectId id, SVersion version, std::vector<ProjectRelativePath> inputs,
                          std::vector<ProjectRelativePath> outputs) noexcept;

        ProjectId Id_;
        SVersion Version_;
        std::vector<ProjectRelativePath> Inputs_;
        std::vector<ProjectRelativePath> Outputs_;
    };

    [[nodiscard]] TResult<ProjectDefinition> ParseProject(std::string_view bytes) noexcept;
} // namespace ue::development
