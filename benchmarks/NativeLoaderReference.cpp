#include "NativeLoaderReference.hpp"

namespace ue::benchmarks
{
    using namespace extension;

    std::expected<SReferencePreparation, SNativeLoadFailure>
    ReferencePrepare(const ExtensionMetadata& candidate, const std::filesystem::path& path,
                     SNativeEnvironmentPolicy environment) noexcept
    {
        using enum ENativeLoadPhase;
        using enum ENativeLoadReason;
        if (!candidate.HasValue() ||
            !std::ranges::any_of(candidate.AbiVersions(), abi::IsKnownAbiVersion))
            return std::unexpected(detail::NativeFailure(Selection, UnsupportedAbi));
        if (!environment.Evaluate || !environment.Evaluate(ENativeEnvironmentStage::Prepare,
                                                           candidate, path, environment.Context))
            return std::unexpected(detail::NativeFailure(Environment, EnvironmentRefused));
        auto file = detail::NativeFile::Prepare(path);
        if (!file)
            return std::unexpected(file.error());
        if (file->Digest() != candidate.DeclaredSha256())
            return std::unexpected(detail::NativeFailure(Integrity, DigestMismatch));
        auto metadata = candidate.Clone();
        if (!metadata)
            return std::unexpected(detail::NativeFailure(Preparation, ResourceExhausted));
        try
        {
            return SReferencePreparation{std::move(*metadata), path, std::move(*file)};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(detail::NativeFailure(Preparation, ResourceExhausted));
        }
    }

    std::expected<SReferenceLoaded, SNativeLoadFailure>
    ReferenceLoad(SReferencePreparation prepared, const ExtensionMetadata& candidate,
                  const ExtensionMetadata& observed, STrustPolicy trust,
                  SNativeEnvironmentPolicy environment) noexcept
    {
        using enum ENativeLoadPhase;
        using enum ENativeLoadReason;
        if (!prepared.File.HasValue() || !candidate.Matches(prepared.Metadata))
            return std::unexpected(detail::NativeFailure(Selection, CandidateMismatch));
        if (!environment.Evaluate || !environment.Evaluate(ENativeEnvironmentStage::Load, candidate,
                                                           prepared.Path, environment.Context))
            return std::unexpected(detail::NativeFailure(Environment, EnvironmentRefused));
        auto metadata = candidate.Clone();
        if (!metadata)
            return std::unexpected(detail::NativeFailure(Trust, ResourceExhausted));
        const auto assessment = TrustAssessment::Evaluate(
            std::move(*metadata), {&observed, prepared.File.Digest()}, trust);
        if (!assessment.IsApproved())
            return std::unexpected(detail::NativeFailure(Trust, TrustRefused));
        if (auto protection = prepared.File.Check(); !protection)
            return std::unexpected(protection.error());

        auto* slot = detail::NativeRetention().Reserve(prepared.File.Size());
        if (!slot)
            return std::unexpected(detail::NativeFailure(Retention, RetentionLimit));
        auto module = prepared.File.Load();
        if (!module)
        {
            slot->File = prepared.File.Release();
            return std::unexpected(module.error());
        }
        slot->Module = *module;
        auto query = prepared.File.Query(*module);
        slot->File = prepared.File.Release();
        if (!query)
            return std::unexpected(query.error());
        auto negotiated = abi::NegotiateAbi(*query, candidate.AbiVersions());
        if (!negotiated)
        {
            auto failure = detail::NativeFailure(Abi, AbiFailure);
            failure.AbiFailure = negotiated.error();
            return std::unexpected(failure);
        }
        return SReferenceLoaded{std::move(prepared.Metadata), *module, negotiated->Descriptor};
    }
} // namespace ue::benchmarks
