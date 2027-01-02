#pragma once

#include "GitRecords.hpp"

#include <array>
#include <optional>
#include <type_traits>

namespace ue::development::detail
{
    // One trusted host context binds one admitted workspace and repository.
    // Read must collect a fresh, supervised result for this exact query.
    // Begin reserves continuous stability. End releases it and attests the
    // entire interval, including detection of changes later reverted.
    struct SGitReader
    {
        void* Context = nullptr;
        std::size_t ObjectWidth = 0;
        TResult<SToolResult> (*Read)(void*, EGitQuery) noexcept = nullptr;
        bool (*Begin)(void*) noexcept = nullptr;
        bool (*End)(void*) noexcept = nullptr;
    };

    class GitObservation final
    {
    public:
        GitObservation(const GitObservation&) = delete;
        GitObservation& operator=(const GitObservation&) = delete;
        [[nodiscard]] EGitQuery Query() const noexcept
        {
            return Query_;
        }
        [[nodiscard]] bool Complete() const noexcept
        {
            return Complete_;
        }
        [[nodiscard]] const TResult<SToolResult>& Result() const& noexcept
        {
            return Result_;
        }
        const TResult<SToolResult>& Result() const&& = delete;

        [[nodiscard]] std::string_view Revision() const& noexcept
        {
            if (!Complete_ || Query_ != EGitQuery::Revision)
                return {};
            return git_records::Bytes(*Result_).substr(0, Width_);
        }
        std::string_view Revision() const&& = delete;

        // Borrowed paths are valid while this observation is alive.
        template <class Visitor> [[nodiscard]] bool Changes(Visitor&& visit) const& noexcept
        {
            static_assert(std::is_nothrow_invocable_v<Visitor&, const SGitChange&>);
            return Complete_ && Query_ != EGitQuery::Revision &&
                   git_records::Scan(Query_, git_records::Bytes(*Result_), Width_, visit);
        }
        template <class Visitor> bool Changes(Visitor&&) const&& = delete;

        explicit GitObservation(SGitReader host, EGitQuery query) noexcept
            : Query_(query), Width_(host.ObjectWidth)
        {
            if (!host.Read || (host.ObjectWidth != 40 && host.ObjectWidth != 64) ||
                (query != EGitQuery::Revision && query != EGitQuery::Status &&
                 query != EGitQuery::Staged && query != EGitQuery::Unstaged))
                return;
            Result_ = host.Read(host.Context, query);
            const auto& result = Result_;
            Complete_ = result && CompleteToolSuccess(*result) &&
                        git_records::Scan(query, git_records::Bytes(*result), host.ObjectWidth,
                                          [](const SGitChange&) noexcept {});
        }

    private:
        EGitQuery Query_ = EGitQuery::Revision;
        std::size_t Width_ = 0;
        TResult<SToolResult> Result_{
            std::unexpected(std::make_error_code(std::errc::invalid_argument))};
        bool Complete_ = false;
    };

    // No interface for retroactively combining unrelated reads.
    class GitReadWindow final
    {
    public:
        GitReadWindow(const GitReadWindow&) = delete;
        GitReadWindow& operator=(const GitReadWindow&) = delete;
        explicit GitReadWindow(SGitReader host) noexcept
        {
            if (!host.Begin || !host.End || !host.Read ||
                (host.ObjectWidth != 40 && host.ObjectWidth != 64) || !host.Begin(host.Context))
                return;

            constexpr std::array queries{EGitQuery::Revision, EGitQuery::Status, EGitQuery::Staged,
                                         EGitQuery::Unstaged};
            for (const auto query : queries)
            {
                auto& item = Items_[Count_++];
                item.emplace(host, query);
                if (!item->Complete())
                    break;
            }
            const bool stable = host.End(host.Context);
            Coherent_ = stable && Count_ == queries.size() && Items_.back()->Complete();
        }
        [[nodiscard]] bool Coherent() const noexcept
        {
            return Coherent_;
        }
        [[nodiscard]] std::size_t Count() const noexcept
        {
            return Count_;
        }
        [[nodiscard]] const GitObservation* At(std::size_t index) const& noexcept
        {
            return index < Count_ ? &*Items_[index] : nullptr;
        }
        const GitObservation* At(std::size_t) const&& = delete;

    private:
        std::array<std::optional<GitObservation>, 4> Items_{};
        std::size_t Count_ = 0;
        bool Coherent_ = false;
    };
} // namespace ue::development::detail
