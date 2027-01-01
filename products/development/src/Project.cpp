#include <ue/development/Project.hpp>

#include "PortablePath.hpp"
#include "PortableText.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <new>
#include <optional>
#include <utility>

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4702)
#endif
#include <json.hpp>
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif

namespace ue::development
{
    namespace
    {
        [[nodiscard]] bool ValidId(std::string_view text) noexcept
        {
            bool first = true;
            bool qualified = false;
            for (const char value : text)
            {
                const bool letter = value >= 'a' && value <= 'z';
                if (first)
                {
                    if (!letter)
                        return false;
                    first = false;
                }
                else if (value == '.')
                {
                    qualified = true;
                    first = true;
                }
                else if (!letter && !(value >= '0' && value <= '9') && value != '_')
                    return false;
            }
            return qualified && !first;
        }

        [[nodiscard]] bool ParseVersion(std::string_view text, SVersion& result) noexcept
        {
            if (text.size() > 32)
                return false;
            for (auto* part : {&result.Major, &result.Minor, &result.Patch})
            {
                const auto dot = text.find('.');
                const auto token = text.substr(0, dot);
                if (token.empty() || (token.size() > 1 && token.front() == '0') ||
                    (part == &result.Patch) != (dot == text.npos))
                    return false;
                const auto parsed =
                    std::from_chars(token.data(), token.data() + token.size(), *part);
                if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size())
                    return false;
                if (dot != text.npos)
                    text.remove_prefix(dot + 1);
            }
            return true;
        }

        [[nodiscard]] TResult<void>
        ValidatePaths(std::span<const ProjectRelativePath> paths) noexcept
        {
            if (paths.size() > MaximumProjectPaths)
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            for (std::size_t index = 0; index < paths.size(); ++index)
            {
                if (paths[index].Text().empty())
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                for (std::size_t prior = 0; prior < index; ++prior)
                {
                    if (product_detail::PathCollision(paths[index].Text(), paths[prior].Text()))
                        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }
            }
            return {};
        }

        using Json = nlohmann::json;

        enum class EField : unsigned
        {
            None,
            Schema,
            Id,
            Version,
            Inputs,
            Outputs
        };

        class ProjectReader final : public nlohmann::json_sax<Json>
        {
        public:
            bool null() override
            {
                return false;
            }

            bool boolean(bool) override
            {
                return false;
            }

            bool number_integer(number_integer_t) override
            {
                return false;
            }

            bool number_float(number_float_t, const string_t&) override
            {
                return false;
            }

            bool binary(binary_t&) override
            {
                return false;
            }

            bool number_unsigned(number_unsigned_t value) override
            {
                if (!Event() || !Root_ || Array_ || Pending_ != EField::Schema)
                    return false;
                if (value != 1)
                    return Refuse(std::errc::operation_not_supported);
                Pending_ = EField::None;
                return true;
            }

            bool key(string_t& keyValue) override
            {
                if (!Event() || !Root_ || Array_ || Pending_ != EField::None)
                    return false;
                constexpr std::array<std::string_view, 5> names{"schema", "id", "version", "inputs",
                                                                "outputs"};
                for (unsigned index = 0; index < names.size(); ++index)
                {
                    if (keyValue != names[index])
                        continue;
                    const unsigned bit = 1U << index;
                    if ((Seen_ & bit) != 0)
                        return false;
                    Seen_ |= bit;
                    Pending_ = static_cast<EField>(index + 1);
                    return true;
                }
                return false;
            }

            bool string(string_t& value) override
            {
                if (!Event() || !Root_)
                    return false;
                if (Array_)
                {
                    auto& paths = Pending_ == EField::Inputs ? Inputs : Outputs;
                    if (paths.size() == MaximumProjectPaths)
                        return Refuse(std::errc::value_too_large);
                    auto path = ProjectRelativePath::Parse(value);
                    if (!path)
                    {
                        Error = path.error();
                        return false;
                    }
                    paths.push_back(std::move(*path));
                    return true;
                }
                if (Pending_ == EField::Id)
                {
                    auto id = ProjectId::Parse(value);
                    if (!id)
                    {
                        Error = id.error();
                        return false;
                    }
                    Id.emplace(std::move(*id));
                }
                else if (Pending_ == EField::Version)
                {
                    if (!ParseVersion(value, Version))
                        return false;
                }
                else
                    return false;
                Pending_ = EField::None;
                return true;
            }

            bool start_object(std::size_t) override
            {
                if (!Event() || Root_ || Complete_)
                    return false;
                Root_ = true;
                return true;
            }

            bool end_object() override
            {
                if (!Event() || !Root_ || Array_ || Pending_ != EField::None || Seen_ != 31U)
                    return false;
                Root_ = false;
                Complete_ = true;
                return true;
            }

            bool start_array(std::size_t) override
            {
                if (!Event() || !Root_ || Array_ ||
                    (Pending_ != EField::Inputs && Pending_ != EField::Outputs))
                    return false;
                Array_ = true;
                return true;
            }

            bool end_array() override
            {
                if (!Event() || !Array_)
                    return false;
                Array_ = false;
                Pending_ = EField::None;
                return true;
            }

            bool parse_error(std::size_t, const std::string&,
                             const nlohmann::detail::exception&) override
            {
                return false;
            }

            [[nodiscard]] bool Complete() const noexcept
            {
                return Complete_ && Id.has_value();
            }

            std::optional<ProjectId> Id;
            SVersion Version{};
            std::vector<ProjectRelativePath> Inputs;
            std::vector<ProjectRelativePath> Outputs;
            std::error_code Error = std::make_error_code(std::errc::invalid_argument);

        private:
            bool Refuse(std::errc error) noexcept
            {
                Error = std::make_error_code(error);
                return false;
            }

            bool Event() noexcept
            {
                return ++Events_ <= 2048 || Refuse(std::errc::value_too_large);
            }

            unsigned Seen_ = 0;
            unsigned Events_ = 0;
            EField Pending_ = EField::None;
            bool Root_ = false;
            bool Array_ = false;
            bool Complete_ = false;
        };
    } // namespace

    ProjectId::ProjectId(std::string text) noexcept : Text_(std::move(text))
    {
    }

    ProjectId::ProjectId(ProjectId&& other) noexcept : Text_(std::move(other.Text_))
    {
        other.Text_.clear();
    }

    ProjectId& ProjectId::operator=(ProjectId&& other) noexcept
    {
        if (this != &other)
        {
            Text_ = std::move(other.Text_);
            other.Text_.clear();
        }
        return *this;
    }

    TResult<ProjectId> ProjectId::Parse(std::string_view text) noexcept
    {
        if (text.size() > 127)
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        if (!ValidId(text))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        try
        {
            return ProjectId{std::string{text}};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }

    std::string_view ProjectId::Text() const& noexcept
    {
        return Text_;
    }

    ProjectRelativePath::ProjectRelativePath(std::string text) noexcept : Text_(std::move(text))
    {
    }

    ProjectRelativePath::ProjectRelativePath(ProjectRelativePath&& other) noexcept
        : Text_(std::move(other.Text_))
    {
        other.Text_.clear();
    }

    ProjectRelativePath& ProjectRelativePath::operator=(ProjectRelativePath&& other) noexcept
    {
        if (this != &other)
        {
            Text_ = std::move(other.Text_);
            other.Text_.clear();
        }
        return *this;
    }

    TResult<ProjectRelativePath> ProjectRelativePath::Parse(std::string_view text) noexcept
    {
        const auto valid = product_detail::ValidateRelativePath(text);
        if (!valid)
            return std::unexpected(valid.error());
        try
        {
            return ProjectRelativePath{std::string{text}};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }

    std::string_view ProjectRelativePath::Text() const& noexcept
    {
        return Text_;
    }

    ProjectDefinition::ProjectDefinition(ProjectId id, SVersion version,
                                         std::vector<ProjectRelativePath> inputs,
                                         std::vector<ProjectRelativePath> outputs) noexcept
        : Id_(std::move(id)), Version_(version), Inputs_(std::move(inputs)),
          Outputs_(std::move(outputs))
    {
    }

    TResult<ProjectDefinition>
    ProjectDefinition::Create(ProjectId id, SVersion version,
                              std::vector<ProjectRelativePath> inputs,
                              std::vector<ProjectRelativePath> outputs) noexcept
    {
        if (id.Text().empty())
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        const auto validInputs = ValidatePaths(inputs);
        if (!validInputs)
            return std::unexpected(validInputs.error());
        const auto validOutputs = ValidatePaths(outputs);
        if (!validOutputs)
            return std::unexpected(validOutputs.error());
        return ProjectDefinition{std::move(id), version, std::move(inputs), std::move(outputs)};
    }

    bool ProjectDefinition::HasValue() const noexcept
    {
        return !Id_.Text().empty();
    }

    const ProjectId& ProjectDefinition::Id() const& noexcept
    {
        return Id_;
    }

    SVersion ProjectDefinition::Version() const noexcept
    {
        return Version_;
    }

    std::span<const ProjectRelativePath> ProjectDefinition::Inputs() const& noexcept
    {
        return Inputs_;
    }

    std::span<const ProjectRelativePath> ProjectDefinition::Outputs() const& noexcept
    {
        return Outputs_;
    }

    TResult<ProjectDefinition> ParseProject(std::string_view bytes) noexcept
    {
        if (bytes.size() > MaximumProjectBytes)
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        if (bytes.empty() || bytes.starts_with("\xef\xbb\xbf") || bytes.find('\0') != bytes.npos ||
            !product_detail::ValidUtf8(bytes))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        try
        {
            ProjectReader reader;
            if (!Json::sax_parse(bytes.begin(), bytes.end(), &reader, Json::input_format_t::json,
                                 true, false) ||
                !reader.Complete())
                return std::unexpected(reader.Error);
            return ProjectDefinition::Create(std::move(*reader.Id), reader.Version,
                                             std::move(reader.Inputs), std::move(reader.Outputs));
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (const Json::exception&)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }
    }
} // namespace ue::development
