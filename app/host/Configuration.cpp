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

#include "CompositionRequest.hpp"
#include "Request.hpp"

#include <array>
#include <charconv>
#include <expected>
#include <new>
#include <system_error>
#include <utility>

namespace ue::host
{
    namespace
    {
        using Json = nlohmann::json;

        template <typename T> bool Decimal(std::string_view text, T& value) noexcept
        {
            if (text.empty() || (text.size() > 1 && text.front() == '0'))
                return false;
            const auto* end = text.data() + text.size();
            const auto result = std::from_chars(text.data(), end, value);
            return result.ec == std::errc{} && result.ptr == end;
        }

        bool Version(std::string_view text, SVersion& version) noexcept
        {
            for (auto* part : {&version.Major, &version.Minor})
            {
                const auto dot = text.find('.');
                if (dot == text.npos || !Decimal(text.substr(0, dot), *part))
                    return false;
                text.remove_prefix(dot + 1);
            }
            return Decimal(text, version.Patch);
        }

        template <typename Id> bool Identifier(std::string_view text, Id& target)
        {
            if (text.size() > 127)
                return false;
            auto id = Id::Parse(text);
            if (!id)
                return false;
            target = std::move(*id);
            return true;
        }

        // Each object occurs at most once. A key belongs to one exact object
        // and must be consumed by its declared scalar or nested object.
        enum class EField
        {
            None,
            Config,
            Request,
            CompositionRequest,
            Schema,
            Limits,
            Maximum,
            Contribution,
            Contract,
            Inputs,
            Input,
            Type,
            Value,
            ContributionId,
            ContributionVersion,
            ContractId,
            ContractVersion,
            Plan,
            PlanId,
            PlanVersion,
            Timeout,
            Count
        };

        struct SField
        {
            EField Parent;
            std::string_view Name;
            EField Field;
        };

        constexpr SField Fields[] = {
            {EField::Config, "schema", EField::Schema},
            {EField::Config, "limits", EField::Limits},
            {EField::Limits, "max_contributions", EField::Maximum},
            {EField::Request, "schema", EField::Schema},
            {EField::Request, "contribution", EField::Contribution},
            {EField::Request, "contract", EField::Contract},
            {EField::Request, "inputs", EField::Inputs},
            {EField::Request, "timeout_ms", EField::Timeout},
            {EField::CompositionRequest, "schema", EField::Schema},
            {EField::CompositionRequest, "plan", EField::Plan},
            {EField::CompositionRequest, "inputs", EField::Inputs},
            {EField::CompositionRequest, "timeout_ms", EField::Timeout},
            {EField::Plan, "id", EField::PlanId},
            {EField::Plan, "version", EField::PlanVersion},
            {EField::Contribution, "id", EField::ContributionId},
            {EField::Contribution, "version", EField::ContributionVersion},
            {EField::Contract, "id", EField::ContractId},
            {EField::Contract, "version", EField::ContractVersion},
            {EField::Inputs, "input", EField::Input},
            {EField::Input, "type", EField::Type},
            {EField::Input, "value", EField::Value},
        };

        class DocumentSax final : public nlohmann::json_sax<Json>
        {
        public:
            DocumentSax(SRequest* request, SCompositionRequest* composition) noexcept
                : Request_(request), Composition_(composition),
                  Pending_(composition ? EField::CompositionRequest
                                       : request ? EField::Request : EField::Config)
            {
            }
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

            bool number_unsigned(number_unsigned_t value) override
            {
                if (!Event())
                    return false;
                switch (std::exchange(Pending_, EField::None))
                {
                case EField::Schema:
                    return value == 1;
                case EField::Maximum:
                    if (value < 1 || value > MaximumContributions)
                        return false;
                    Maximum_ = static_cast<std::size_t>(value);
                    return true;
                case EField::Timeout:
                    if ((!Request_ && !Composition_) || value < 1 || value > 60000)
                        return false;
                    if (Request_)
                        Request_->TimeoutMs = static_cast<std::uint32_t>(value);
                    else
                        Composition_->TimeoutMs = static_cast<std::uint32_t>(value);
                    return true;
                default:
                    return false;
                }
            }

            bool string(string_t& text) override
            {
                if (!Event() || (!Request_ && !Composition_))
                    return false;
                switch (std::exchange(Pending_, EField::None))
                {
                case EField::ContributionId:
                    return Request_ && Identifier(text, Request_->Contribution);
                case EField::ContractId:
                    return Request_ && Identifier(text, Request_->Contract);
                case EField::ContributionVersion:
                    return Request_ && Version(text, Request_->ContributionVersion);
                case EField::ContractVersion:
                    return Request_ && Version(text, Request_->ContractVersion);
                case EField::PlanId:
                    return Composition_ && Identifier(text, Composition_->Plan);
                case EField::PlanVersion:
                    return Composition_ && Version(text, Composition_->PlanVersion);
                case EField::Type:
                    return text == "uint64";
                case EField::Value:
                    return Decimal(text, Request_ ? Request_->Input : Composition_->Input);
                default:
                    return false;
                }
            }

            bool start_object(std::size_t) override
            {
                if (!Event() || Depth_ >= MaximumDocumentDepth)
                    return false;
                for (const auto& field : Fields)
                    if (field.Parent == Pending_)
                    {
                        Stack_[Depth_++] = std::exchange(Pending_, EField::None);
                        return true;
                    }
                return false;
            }

            bool key(string_t& name) override
            {
                if (!Event() || !Depth_ || Pending_ != EField::None ||
                    name.size() > MaximumKeyBytes)
                    return false;
                for (const auto& field : Fields)
                    if (field.Parent == Stack_[Depth_ - 1] && name == field.Name)
                    {
                        auto& seen = Seen_[static_cast<std::size_t>(field.Field)];
                        if (seen)
                            return false;
                        seen = true;
                        Pending_ = field.Field;
                        return true;
                    }
                return false;
            }

            bool end_object() override
            {
                if (!Event() || Pending_ != EField::None || !Depth_)
                    return false;
                const auto parent = Stack_[--Depth_];
                for (const auto& field : Fields)
                    if (field.Parent == parent && field.Field != EField::Limits &&
                        field.Field != EField::Maximum &&
                        !Seen_[static_cast<std::size_t>(field.Field)])
                        return false;
                return true;
            }

            bool Complete() const noexcept
            {
                return Depth_ == 0 && Pending_ == EField::None;
            }
            std::size_t Maximum() const noexcept
            {
                return Maximum_;
            }

        private:
            bool Event() noexcept
            {
                return ++Events_ <= MaximumDocumentEvents;
            }
            SRequest* Request_;
            SCompositionRequest* Composition_;
            EField Pending_;
            std::array<EField, MaximumDocumentDepth> Stack_{};
            std::array<bool, static_cast<std::size_t>(EField::Count)> Seen_{};
            std::size_t Depth_ = 0;
            std::size_t Events_ = 0;
            std::size_t Maximum_ = Configuration{}.MaxContributions();
        };

        TResult<std::size_t> Parse(std::string_view bytes, SRequest* request,
                                   SCompositionRequest* composition = nullptr) noexcept
        {
            if (bytes.size() > MaximumDocumentBytes)
                return std::unexpected(std::make_error_code(std::errc::file_too_large));
            // The pinned lexer treats raw NUL as EOF. Reject it before parsing.
            const auto invalid = std::make_error_code(std::errc::invalid_argument);
            if (bytes.empty() || bytes.find('\0') != std::string_view::npos ||
                bytes.starts_with("\xEF\xBB\xBF"))
                return std::unexpected(invalid);
            try
            {
                DocumentSax sax{request, composition};
                if (!Json::sax_parse(bytes.begin(), bytes.end(), &sax, Json::input_format_t::json,
                                     true, false) ||
                    !sax.Complete())
                    return std::unexpected(invalid);
                return sax.Maximum();
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (...)
            {
                return std::unexpected(invalid);
            }
        }
    } // namespace

    TResult<Configuration> ParseConfiguration(std::string_view bytes) noexcept
    {
        const auto maximum = Parse(bytes, nullptr);
        if (!maximum)
            return std::unexpected(maximum.error());
        return Configuration{*maximum};
    }

    TResult<SRequest> ParseRequest(std::string_view bytes) noexcept
    {
        SRequest request;
        if (const auto parsed = Parse(bytes, &request); !parsed)
            return std::unexpected(parsed.error());
        return request;
    }

    TResult<SCompositionRequest> ParseCompositionRequest(std::string_view bytes) noexcept
    {
        SCompositionRequest request;
        if (const auto parsed = Parse(bytes, nullptr, &request); !parsed)
            return std::unexpected(parsed.error());
        return request;
    }
} // namespace ue::host
