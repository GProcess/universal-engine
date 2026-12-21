#pragma once

#include <ue/extension/NativeLoader.hpp>

namespace ue::benchmarks
{
    // Reference workload for a single already selected candidate only.
    // Same native primitives and owned results, manually orchestrated.
    struct SReferencePreparation
    {
        extension::ExtensionMetadata Metadata;
        std::filesystem::path Path;
        extension::detail::NativeFile File;
    };

    struct SReferenceLoaded
    {
        extension::ExtensionMetadata Metadata;
        extension::detail::NativeModuleHandle Module;
        ue_abi_extension_descriptor Value;

        [[nodiscard]] std::optional<ue_abi_extension_descriptor> Descriptor() const noexcept
        {
            return Metadata.HasValue() ? std::optional{Value} : std::nullopt;
        }
    };

    std::expected<SReferencePreparation, extension::SNativeLoadFailure>
    ReferencePrepare(const extension::ExtensionMetadata&, const std::filesystem::path&,
                     extension::SNativeEnvironmentPolicy) noexcept;

    std::expected<SReferenceLoaded, extension::SNativeLoadFailure>
    ReferenceLoad(SReferencePreparation, const extension::ExtensionMetadata&,
                  const extension::ExtensionMetadata&, extension::STrustPolicy,
                  extension::SNativeEnvironmentPolicy) noexcept;
} // namespace ue::benchmarks
