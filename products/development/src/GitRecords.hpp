#pragma once

#include "ToolResultChecks.hpp"

#include <algorithm>
#include <string_view>

namespace ue::development::detail
{
    enum class EGitQuery
    {
        Revision,
        Status,
        Staged,
        Unstaged
    };

    // Paths are opaque bytes, never commands, display text or filesystem authority.
    struct SGitChange
    {
        std::string_view Path;
        char Index = '.';
        char WorkTree = '.';
    };

    namespace git_records
    {
        using Text = std::string_view;

        [[nodiscard]] inline Text Take(Text& input, char delimiter) noexcept
        {
            const auto end = input.find(delimiter);
            if (end == Text::npos)
                return {};
            const auto field = input.substr(0, end);
            input.remove_prefix(end + 1);
            return field;
        }

        [[nodiscard]] inline bool Object(Text value, std::size_t width) noexcept
        {
            return value.size() == width &&
                   std::ranges::all_of(
                       value,
                       [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
        }

        [[nodiscard]] inline bool Mode(Text mode) noexcept
        {
            return mode == "000000" || mode == "100644" || mode == "100755" || mode == "120000";
        }

        [[nodiscard]] inline bool Entry(Text mode, Text object, std::size_t width) noexcept
        {
            return Mode(mode) && Object(object, width) &&
                   ((mode == "000000") == (object.find_first_not_of('0') == Text::npos));
        }

        [[nodiscard]] inline bool Transition(Text from, Text to, char kind) noexcept
        {
            if (from == "000000")
                return to == "000000" ? kind == '.' : kind == 'A';
            if (to == "000000")
                return kind == 'D';
            if (from.front() != to.front() || from[1] != to[1])
                return kind == 'T';
            return kind == 'M' || (kind == '.' && from == to);
        }

        [[nodiscard]] inline bool Status(Text& input, std::size_t width, SGitChange& item) noexcept
        {
            auto line = Take(input, '\0');
            if (line.starts_with("? "))
            {
                item = {line.substr(2), '?', '?'};
                return !item.Path.empty();
            }
            if (Take(line, ' ') != "1")
                return false;
            const auto xy = Take(line, ' ');
            constexpr Text changes = ".AMDT";
            if (xy.size() != 2 || xy == ".." || changes.find(xy[0]) == Text::npos ||
                changes.find(xy[1]) == Text::npos || Take(line, ' ') != "N...")
                return false;
            const auto head = Take(line, ' ');
            const auto index = Take(line, ' ');
            const auto work = Take(line, ' ');
            const auto original = Take(line, ' ');
            const auto staged = Take(line, ' ');
            if (!Entry(head, original, width) || !Entry(index, staged, width) || !Mode(work) ||
                !Transition(head, index, xy[0]) || !Transition(index, work, xy[1]) ||
                (xy[0] == '.' && original != staged) || line.empty())
                return false;
            item = {line, xy[0], xy[1]};
            return true;
        }

        [[nodiscard]] inline bool Raw(Text& input, bool staged, std::size_t width,
                                      SGitChange& item) noexcept
        {
            auto header = Take(input, '\0');
            if (!header.starts_with(':'))
                return false;
            header.remove_prefix(1);
            const auto from = Take(header, ' ');
            const auto to = Take(header, ' ');
            const auto oldId = Take(header, ' ');
            const auto newId = Take(header, ' ');
            if (!Entry(from, oldId, width) || !Mode(to) ||
                !(staged ? Entry(to, newId, width) : Object(newId, width)) || header.size() != 1 ||
                Text("AMDT").find(header.front()) == Text::npos)
                return false;
            const char kind = header.front();
            if (!Transition(from, to, kind) ||
                (!staged && newId.find_first_not_of('0') != Text::npos))
                return false;
            item = {Take(input, '\0'), staged ? kind : '.', staged ? '.' : kind};
            return !item.Path.empty();
        }

        // A caller can publish a view only after checking the entire capture.
        template <class Visitor>
        [[nodiscard]] bool Scan(EGitQuery query, Text input, std::size_t width,
                                Visitor&& visit) noexcept
        {
            if (width != 40 && width != 64)
                return false;
            if (query == EGitQuery::Revision)
                return input.size() == width + 1 && input.back() == '\n' &&
                       Object(input.substr(0, width), width) &&
                       input.find_first_not_of('0') < width;
            if (query != EGitQuery::Status && query != EGitQuery::Staged &&
                query != EGitQuery::Unstaged)
                return false;
            while (!input.empty())
            {
                SGitChange item;
                if (!(query == EGitQuery::Status
                          ? Status(input, width, item)
                          : Raw(input, query == EGitQuery::Staged, width, item)))
                    return false;
                visit(static_cast<const SGitChange&>(item));
            }
            return true;
        }

        [[nodiscard]] inline Text Bytes(const SToolResult& result) noexcept
        {
            const auto& data = result.Stdout.Retained;
            if (data.empty())
                return {};
            return {reinterpret_cast<const char*>(data.data()), data.size()};
        }
    } // namespace git_records
} // namespace ue::development::detail
