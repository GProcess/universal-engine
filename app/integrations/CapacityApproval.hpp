#pragma once

#include <ue/extension/Metadata.hpp>

#include <optional>
#include <string_view>

namespace ue::host::capacity
{
    // Private prebuilt deployment format. The supplied identities must come
    // from the running image, its immutable pins and the OS, never this file.
    struct SDeploymentIdentity
    {
        std::string_view Revision;
        std::string_view Host;
        std::string_view Native;
        std::string_view External;
        std::string_view Operator;
    };

    inline constexpr std::size_t MaxApprovalBytes = 768;

    struct SApproval
    {
        bool Receipt = false;
    };

    [[nodiscard]] inline std::optional<SApproval>
    ReadApproval(std::string_view bytes, const SDeploymentIdentity& identity) noexcept
    {
        using extension::IsSha256Hex;
        if (bytes.size() > MaxApprovalBytes || identity.Revision.size() != 40 ||
            identity.Revision.find_first_not_of("0123456789abcdef") != std::string_view::npos ||
            !IsSha256Hex(identity.Host) || !IsSha256Hex(identity.Native) ||
            !IsSha256Hex(identity.External) || identity.Operator.empty() ||
            identity.Operator.size() > 184 ||
            identity.Operator.find_first_not_of("0123456789S-") != std::string_view::npos)
            return {};

        const auto take = [&](std::string_view prefix, std::string_view value)
        {
            if (!bytes.starts_with(prefix))
                return false;
            bytes.remove_prefix(prefix.size());
            if (!bytes.starts_with(value))
                return false;
            bytes.remove_prefix(value.size());
            if (!bytes.starts_with('\n'))
                return false;
            bytes.remove_prefix(1);
            return true;
        };
        constexpr std::string_view key = "approval=";
        if (!take("schema=", "2") || !take("revision=", identity.Revision) ||
            !take("host_sha256=", identity.Host) || !take("native_sha256=", identity.Native) ||
            !take("external_sha256=", identity.External) || !take("operator=", identity.Operator) ||
            !bytes.starts_with(key))
            return {};

        const auto tail = bytes.substr(key.size());
        const auto reference = tail.substr(0, tail.find('\n'));
        constexpr auto alphabet =
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-";
        if (reference.empty() || reference.size() > 64 ||
            reference.find_first_not_of(alphabet) != std::string_view::npos ||
            !take(key, reference))
            return {};
        if (bytes == "receipt=off\n")
            return SApproval{};
        if (bytes == "receipt=on\n")
            return SApproval{true};
        return {};
    }
} // namespace ue::host::capacity
