#include "Configuration.hpp"

// The exact hash-verified nlohmann/json 3.12.0 header instantiates binary
// readers through sax_parse, even for the JSON-text-only input format.
// MSVC emits C4702 in byte_swap after its constexpr integral return.
// Limit this compiler-only disposition to the vendor include; restore /WX
// and the original warning state before compiling any host-owned code.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4702)
#endif
#include <json.hpp>
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif

#include <expected>
#include <new>
#include <system_error>

namespace ue::host
{
    namespace
    {
        using Json = nlohmann::json;

        // Only schema-defined fields are accepted; no generic DOM is constructed.
        class ConfigurationSax final : public nlohmann::json_sax<Json>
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

            bool number_unsigned(number_unsigned_t value) override
            {
                if (!Event())
                {
                    return false;
                }

                if (Depth_ == 1 && Pending_ == EField::Schema && value == 1)
                {
                    Pending_ = EField::None;
                    return true;
                }

                if (Depth_ == 2 && Pending_ == EField::Maximum && value >= 1 &&
                    value <= MaximumContributions)
                {
                    Maximum_ = static_cast<std::size_t>(value);
                    Pending_ = EField::None;
                    return true;
                }

                return false;
            }

            bool number_float(number_float_t, const string_t&) override
            {
                return false;
            }

            bool string(string_t&) override
            {
                return false;
            }

            bool binary(binary_t&) override
            {
                return false;
            }

            bool start_object(std::size_t) override
            {
                if (!Event() || Depth_ >= MaximumDocumentDepth || Closed_)
                {
                    return false;
                }

                if (Depth_ == 0 && !RootSeen_)
                {
                    RootSeen_ = true;
                    ++Depth_;
                    return true;
                }

                if (Depth_ == 1 && Pending_ == EField::Limits)
                {
                    Pending_ = EField::None;
                    ++Depth_;
                    return true;
                }

                return false;
            }

            bool key(string_t& key) override
            {
                if (!Event() || Pending_ != EField::None || key.size() > MaximumKeyBytes)
                {
                    return false;
                }

                if (Depth_ == 1 && key == "schema" && !SchemaSeen_)
                {
                    SchemaSeen_ = true;
                    Pending_ = EField::Schema;
                    return true;
                }

                if (Depth_ == 1 && key == "limits" && !LimitsSeen_)
                {
                    LimitsSeen_ = true;
                    Pending_ = EField::Limits;
                    return true;
                }

                if (Depth_ == 2 && key == "max_contributions" && !MaximumSeen_)
                {
                    MaximumSeen_ = true;
                    Pending_ = EField::Maximum;
                    return true;
                }

                return false;
            }

            bool end_object() override
            {
                if (!Event() || Pending_ != EField::None || Depth_ == 0)
                {
                    return false;
                }

                if (Depth_ == 1)
                {
                    if (!SchemaSeen_)
                    {
                        return false;
                    }

                    Closed_ = true;
                }

                --Depth_;
                return true;
            }

            bool start_array(std::size_t) override
            {
                return false;
            }

            bool end_array() override
            {
                return false;
            }

            bool parse_error(std::size_t, const std::string&,
                             const nlohmann::detail::exception&) override
            {
                return false;
            }

            [[nodiscard]] bool Complete() const noexcept
            {
                return RootSeen_ && Closed_ && SchemaSeen_ && Depth_ == 0 &&
                       Pending_ == EField::None;
            }

            [[nodiscard]] std::size_t Maximum() const noexcept
            {
                return Maximum_;
            }

        private:
            enum class EField
            {
                None,
                Schema,
                Limits,
                Maximum
            };

            bool Event() noexcept
            {
                if (Events_ == MaximumDocumentEvents)
                {
                    return false;
                }

                ++Events_;
                return true;
            }

            std::size_t Depth_ = 0;
            std::size_t Events_ = 0;
            std::size_t Maximum_ = Configuration{}.MaxContributions();
            EField Pending_ = EField::None;
            bool RootSeen_ = false;
            bool Closed_ = false;
            bool SchemaSeen_ = false;
            bool LimitsSeen_ = false;
            bool MaximumSeen_ = false;
        };
    } // namespace

    TResult<Configuration> ParseConfiguration(std::string_view bytes) noexcept
    {
        if (bytes.size() > MaximumDocumentBytes)
        {
            return std::unexpected(std::make_error_code(std::errc::file_too_large));
        }

        // Raw NUL can terminate the pinned lexer; BOM is not part of this profile.
        if (bytes.empty() || bytes.find('\0') != std::string_view::npos ||
            bytes.starts_with("\xEF\xBB\xBF"))
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        try
        {
            ConfigurationSax sax;

            if (!Json::sax_parse(bytes.begin(), bytes.end(), &sax, Json::input_format_t::json, true,
                                 false) ||
                !sax.Complete())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return Configuration{sax.Maximum()};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (...)
        {
            // Do not expose parser diagnostics containing user-controlled bytes.
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }
    }
} // namespace ue::host
