#pragma once

#include <ue/foundation/Result.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace ue::contract
{
    namespace detail
    {
        [[nodiscard]] constexpr bool IsCanonicalInformationName(std::string_view name) noexcept
        {
            if (name.empty() || name.front() < 'a' || name.front() > 'z')
            {
                return false;
            }

            for (const char character : name)
            {
                const bool letter = character >= 'a' && character <= 'z';

                const bool digit = character >= '0' && character <= '9';

                if (!letter && !digit && character != '_')
                {
                    return false;
                }
            }

            return true;
        }
    } // namespace detail

    enum class EInformationPresence
    {
        Required,
        Optional
    };

    class InformationRequirement final
    {
    public:
        InformationRequirement(const InformationRequirement&) = default;

        InformationRequirement(InformationRequirement&& other) noexcept
            : Name_(std::move(other.Name_)),
              Representation_(std::exchange(other.Representation_, nullptr)),
              Presence_(other.Presence_)
        {
            other.Name_.clear();
        }

        InformationRequirement& operator=(const InformationRequirement&) = delete;

        InformationRequirement& operator=(InformationRequirement&&) = delete;

        [[nodiscard]] static TResult<InformationRequirement>
        Create(std::string_view name,
               std::reference_wrapper<const information::NativeRepresentation> representation,
               EInformationPresence presence)
        {
            if (!detail::IsCanonicalInformationName(name) || !representation.get().HasValue() ||
                (presence != EInformationPresence::Required &&
                 presence != EInformationPresence::Optional))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return InformationRequirement{name, representation.get(), presence};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return !Name_.empty() && Representation_ != nullptr;
        }

        [[nodiscard]] std::string_view Name() const& noexcept
        {
            return Name_;
        }

        std::string_view Name() const&& = delete;

        [[nodiscard]] const information::NativeRepresentation* Representation() const noexcept
        {
            return HasValue() ? Representation_ : nullptr;
        }

        [[nodiscard]] EInformationPresence Presence() const noexcept
        {
            return Presence_;
        }

        [[nodiscard]] bool IsRequired() const noexcept
        {
            return HasValue() && Presence_ == EInformationPresence::Required;
        }

    private:
        InformationRequirement(std::string_view name,
                               const information::NativeRepresentation& representation,
                               EInformationPresence presence)
            : Name_(name), Representation_(&representation), Presence_(presence)
        {
        }

        std::string Name_;
        const information::NativeRepresentation* Representation_;
        EInformationPresence Presence_;
    };
} // namespace ue::contract
