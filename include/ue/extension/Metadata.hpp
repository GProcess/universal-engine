#pragma once

#include <ue/Version.hpp>
#include <ue/abi/Compatibility.hpp>
#include <ue/information/Identity.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <new>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace ue::extension
{
    inline constexpr std::uint32_t MetadataSchemaV1 = 1;
    inline constexpr std::size_t MaxMetadataBytes = 1024;
    inline constexpr std::size_t MaxExtensionIdBytes = 255;
    inline constexpr std::size_t MaxAbiVersions = 8;
    inline constexpr std::size_t Sha256HexBytes = 64;

    enum class EMetadataError
    {
        SizeLimit,
        Malformed,
        UnsupportedSchema,
        InvalidIdentity,
        InvalidAbiVersions,
        InvalidDigest,
        ResourceExhausted
    };

    [[nodiscard]] constexpr bool IsSha256Hex(std::string_view value) noexcept
    {
        return value.size() == Sha256HexBytes &&
               std::all_of(value.begin(), value.end(), [](char c)
                           { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
    }

    // Owned, validated metadata, independent of the declaration format.
    // The digest is a declaration, not evidence that any artifact was inspected.
    class ExtensionMetadata final
    {
    public:
        ExtensionMetadata(const ExtensionMetadata&) = delete;
        ExtensionMetadata& operator=(const ExtensionMetadata&) = delete;
        ExtensionMetadata(ExtensionMetadata&&) noexcept = default;
        ExtensionMetadata& operator=(ExtensionMetadata&&) noexcept = default;

        [[nodiscard]] static std::expected<ExtensionMetadata, EMetadataError>
        Create(std::uint32_t schema, std::string_view id, SVersion version,
               std::span<const abi::SAbiVersion> versions, std::string_view digest) noexcept
        {
            if (schema != MetadataSchemaV1)
            {
                return std::unexpected(EMetadataError::UnsupportedSchema);
            }
            if (id.empty() || id.size() > MaxExtensionIdBytes)
            {
                return std::unexpected(EMetadataError::InvalidIdentity);
            }
            if (versions.empty() || versions.size() > MaxAbiVersions)
            {
                return std::unexpected(EMetadataError::InvalidAbiVersions);
            }
            for (std::size_t i = 0; i < versions.size(); ++i)
            {
                if (versions[i].Major == 0 ||
                    std::find(versions.begin(), versions.begin() + static_cast<std::ptrdiff_t>(i),
                              versions[i]) != versions.begin() + static_cast<std::ptrdiff_t>(i))
                {
                    return std::unexpected(EMetadataError::InvalidAbiVersions);
                }
            }
            if (!IsSha256Hex(digest))
            {
                return std::unexpected(EMetadataError::InvalidDigest);
            }

            try
            {
                auto parsed = information::ExtensionId::Parse(id);
                if (!parsed)
                {
                    return std::unexpected(EMetadataError::InvalidIdentity);
                }
                return ExtensionMetadata{std::move(*parsed), version, versions, digest};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(EMetadataError::ResourceExhausted);
            }
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Id_.HasValue();
        }

        [[nodiscard]] std::uint32_t Schema() const noexcept
        {
            return MetadataSchemaV1;
        }

        [[nodiscard]] const information::ExtensionId& Id() const& noexcept
        {
            return Id_;
        }
        const information::ExtensionId& Id() const&& = delete;

        [[nodiscard]] SVersion Version() const noexcept
        {
            return Version_;
        }

        [[nodiscard]] std::span<const abi::SAbiVersion> AbiVersions() const& noexcept
        {
            return HasValue() ? std::span<const abi::SAbiVersion>{Versions_.data(), Count_}
                              : std::span<const abi::SAbiVersion>{};
        }
        std::span<const abi::SAbiVersion> AbiVersions() const&& = delete;

        [[nodiscard]] std::string_view DeclaredSha256() const& noexcept
        {
            return HasValue() ? std::string_view{Digest_.data(), Digest_.size()}
                              : std::string_view{};
        }
        std::string_view DeclaredSha256() const&& = delete;

        [[nodiscard]] bool Matches(const ExtensionMetadata& other) const noexcept
        {
            return HasValue() && other.HasValue() && Schema() == other.Schema() &&
                   Id_ == other.Id_ && Version_.Major == other.Version_.Major &&
                   Version_.Minor == other.Version_.Minor &&
                   Version_.Patch == other.Version_.Patch &&
                   std::ranges::equal(AbiVersions(), other.AbiVersions()) &&
                   DeclaredSha256() == other.DeclaredSha256();
        }

    private:
        ExtensionMetadata(information::ExtensionId id, SVersion version,
                          std::span<const abi::SAbiVersion> versions,
                          std::string_view digest) noexcept
            : Id_(std::move(id)), Version_(version), Count_(versions.size())
        {
            std::copy(versions.begin(), versions.end(), Versions_.begin());
            std::copy(digest.begin(), digest.end(), Digest_.begin());
        }

        information::ExtensionId Id_;
        SVersion Version_;
        std::array<abi::SAbiVersion, MaxAbiVersions> Versions_{};
        std::size_t Count_;
        std::array<char, Sha256HexBytes> Digest_{};
    };

    namespace detail
    {
        [[nodiscard]] inline std::optional<std::string_view>
        TakeField(std::string_view& text, std::string_view prefix) noexcept
        {
            if (!text.starts_with(prefix))
            {
                return {};
            }
            const auto end = text.find('\n');
            if (end == std::string_view::npos || end <= prefix.size())
            {
                return {};
            }
            const auto value = text.substr(prefix.size(), end - prefix.size());
            text.remove_prefix(end + 1);
            return value;
        }

        [[nodiscard]] inline bool ParseUnsigned(std::string_view text,
                                                std::uint32_t& value) noexcept
        {
            if (text.empty() || (text.size() > 1 && text.front() == '0') ||
                text.front() < '0' || text.front() > '9')
            {
                return false;
            }
            const auto end = text.data() + text.size();
            const auto parsed = std::from_chars(text.data(), end, value);
            return parsed.ec == std::errc{} && parsed.ptr == end;
        }

        template <std::size_t Count>
        [[nodiscard]] bool ParseVersion(std::string_view text,
                                        std::array<std::uint32_t, Count>& values) noexcept
        {
            for (std::size_t i = 0; i < Count; ++i)
            {
                const auto separator = text.find('.');
                if (i + 1 == Count)
                {
                    return separator == std::string_view::npos && ParseUnsigned(text, values[i]);
                }
                if (separator == std::string_view::npos ||
                    !ParseUnsigned(text.substr(0, separator), values[i]))
                {
                    return false;
                }
                text.remove_prefix(separator + 1);
            }
            return false;
        }
    } // namespace detail

    // Analyze only caller-selected declaration bytes; no I/O or native entry point.
    [[nodiscard]] inline std::expected<ExtensionMetadata, EMetadataError>
    DiscoverExtension(std::string_view text) noexcept
    {
        using enum EMetadataError;
        if (text.size() > MaxMetadataBytes)
        {
            return std::unexpected(SizeLimit);
        }

        const auto schemaText = detail::TakeField(text, "schema=");
        std::uint32_t schema = 0;
        if (!schemaText || !detail::ParseUnsigned(*schemaText, schema))
        {
            return std::unexpected(Malformed);
        }
        if (schema != MetadataSchemaV1)
        {
            return std::unexpected(UnsupportedSchema);
        }

        const auto id = detail::TakeField(text, "id=");
        const auto version = detail::TakeField(text, "version=");
        const auto abiText = detail::TakeField(text, "abi=");
        const auto digest = detail::TakeField(text, "sha256=");
        if (!id || !version || !abiText || !digest || !text.empty())
        {
            return std::unexpected(Malformed);
        }

        std::array<std::uint32_t, 3> parts{};
        if (!detail::ParseVersion(*version, parts))
        {
            return std::unexpected(Malformed);
        }

        std::array<abi::SAbiVersion, MaxAbiVersions> versions{};
        std::size_t count = 0;
        auto remaining = *abiText;
        while (true)
        {
            if (count == versions.size())
            {
                return std::unexpected(InvalidAbiVersions);
            }
            const auto comma = remaining.find(',');
            std::array<std::uint32_t, 2> abiParts{};
            if (!detail::ParseVersion(remaining.substr(0, comma), abiParts))
            {
                return std::unexpected(InvalidAbiVersions);
            }
            versions[count++] = {abiParts[0], abiParts[1]};
            if (comma == std::string_view::npos)
            {
                break;
            }
            remaining.remove_prefix(comma + 1);
        }

        return ExtensionMetadata::Create(schema, *id, {parts[0], parts[1], parts[2]},
                                         {versions.data(), count}, *digest);
    }
} // namespace ue::extension
