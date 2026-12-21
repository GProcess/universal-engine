#pragma once

#include <ue/extension/NativeLoadTypes.hpp>

#if defined(_WIN32)
#include <ue/extension/detail/NativeLoaderWindows.hpp>
#elif defined(__linux__)
#include <ue/extension/detail/NativeLoaderLinux.hpp>
#else
namespace ue::extension::detail
{
    using NativeModuleHandle = void*;
    using NativeFileHandle = int;
    inline constexpr NativeFileHandle InvalidNativeFile = -1;
    struct NativeFile
    {
        static std::expected<NativeFile, SNativeLoadFailure>
        Prepare(const std::filesystem::path&) noexcept
        {
            return std::unexpected(Unsupported());
        }
        bool HasValue() const noexcept
        {
            return false;
        }
        std::size_t Size() const noexcept
        {
            return 0;
        }
        std::string_view Digest() const noexcept
        {
            return {};
        }
        std::expected<void, SNativeLoadFailure> Check() const noexcept
        {
            return std::unexpected(Unsupported());
        }
        std::expected<NativeModuleHandle, SNativeLoadFailure> Load() const noexcept
        {
            return std::unexpected(Unsupported());
        }
        std::expected<ue_abi_extension_query_fn, SNativeLoadFailure>
        Query(NativeModuleHandle) const noexcept
        {
            return std::unexpected(Unsupported());
        }
        NativeFileHandle Release() noexcept
        {
            return InvalidNativeFile;
        }

    private:
        static SNativeLoadFailure Unsupported() noexcept
        {
            return NativeFailure(ENativeLoadPhase::Preparation,
                                 ENativeLoadReason::UnsupportedPlatform);
        }
    };
} // namespace ue::extension::detail
#endif

#include <atomic>

namespace ue::extension
{
    class NativeLoader;

    namespace detail
    {
        struct SRetainedNativeAttempt;
    }
    class ActivationCoordinator;
    class NativePublication;
    class NativeLifetime;

    class PreparedNativeArtifact final
    {
    public:
        PreparedNativeArtifact(const PreparedNativeArtifact&) = delete;
        PreparedNativeArtifact& operator=(const PreparedNativeArtifact&) = delete;
        PreparedNativeArtifact(PreparedNativeArtifact&&) noexcept = default;
        PreparedNativeArtifact& operator=(PreparedNativeArtifact&&) noexcept = default;

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Metadata_.HasValue() && File_.HasValue();
        }
        [[nodiscard]] const ExtensionMetadata& Metadata() const& noexcept
        {
            return Metadata_;
        }
        const ExtensionMetadata& Metadata() const&& = delete;

    private:
        friend class NativeLoader;
        PreparedNativeArtifact(ExtensionMetadata metadata, std::filesystem::path path,
                               detail::NativeFile file) noexcept
            : Metadata_(std::move(metadata)), Path_(std::move(path)), File_(std::move(file))
        {
        }
        ExtensionMetadata Metadata_;
        std::filesystem::path Path_;
        detail::NativeFile File_;
    };

    // Move-only logical ownership of a negotiated module. The underlying OS
    // reference is retained unless explicitly released by NativeLifetime.
    // No query pointer or generic native handle escapes this API.
    class LoadedNativeModule final
    {
    public:
        LoadedNativeModule(const LoadedNativeModule&) = delete;
        LoadedNativeModule& operator=(const LoadedNativeModule&) = delete;
        LoadedNativeModule(LoadedNativeModule&&) noexcept = default;
        LoadedNativeModule& operator=(LoadedNativeModule&&) noexcept = default;

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Metadata_.HasValue();
        }
        [[nodiscard]] const ExtensionMetadata& Metadata() const& noexcept
        {
            return Metadata_;
        }
        const ExtensionMetadata& Metadata() const&& = delete;
        [[nodiscard]] std::optional<ue_abi_extension_descriptor> Descriptor() const noexcept
        {
            return HasValue() ? std::optional{Descriptor_} : std::nullopt;
        }

    private:
        friend class NativeLoader;
        friend class ActivationCoordinator;
        friend class NativePublication;
        friend class NativeLifetime;
        LoadedNativeModule(ExtensionMetadata metadata, detail::NativeModuleHandle module,
                           ue_abi_extension_descriptor descriptor,
                           detail::SRetainedNativeAttempt* retained) noexcept
            : Metadata_(std::move(metadata)), Module_(module), Descriptor_(descriptor),
              Retained_(retained)
        {
        }
        ExtensionMetadata Metadata_;
        [[maybe_unused]] detail::NativeModuleHandle Module_;
        ue_abi_extension_descriptor Descriptor_;
        detail::SRetainedNativeAttempt* Retained_;
    };

    namespace detail
    {
        // Optional host-linked adapter state, not core or a registry. Each
        // actual load attempt permanently consumes one slot, including OS
        // failures, because code or imports may already have executed.
        struct SRetainedNativeAttempt
        {
            NativeFileHandle File = InvalidNativeFile;
            NativeModuleHandle Module = nullptr;
            // Producer-owned state, retained with its exact native attempt.
            // A failed cleanup may leave an opaque, unusable residual value.
            void* Instance = nullptr;
        };

        struct SNativeRetention
        {
            std::atomic_size_t Count{0};
            std::atomic_size_t Bytes{0};
            std::array<SRetainedNativeAttempt, MaxNativeRetainedAttempts> Slots{};

            [[nodiscard]] SRetainedNativeAttempt* Reserve(std::size_t size) noexcept
            {
                auto bytes = Bytes.load(std::memory_order_relaxed);
                do
                {
                    if (size > MaxNativeRetainedBytes - bytes)
                        return nullptr;
                } while (
                    !Bytes.compare_exchange_weak(bytes, bytes + size, std::memory_order_relaxed));
                auto count = Count.load(std::memory_order_relaxed);
                do
                {
                    if (count >= Slots.size())
                    {
                        Bytes.fetch_sub(size, std::memory_order_relaxed);
                        return nullptr;
                    }
                } while (!Count.compare_exchange_weak(count, count + 1, std::memory_order_relaxed));
                return &Slots[count];
            }
        };

        inline SNativeRetention& NativeRetention() noexcept
        {
            static SNativeRetention retained;
            return retained;
        }
    } // namespace detail

    // One host-selected plan; serialized use. No implicit activation or
    // unload. Host callbacks must be trusted, synchronous and non-reentrant.
    class NativeLoader final
    {
    public:
        explicit NativeLoader(DependencyPlan plan) noexcept : Plan_(std::move(plan))
        {
        }
        NativeLoader(const NativeLoader&) = delete;
        NativeLoader& operator=(const NativeLoader&) = delete;
        NativeLoader(NativeLoader&&) = delete;
        NativeLoader& operator=(NativeLoader&&) = delete;

        [[nodiscard]] std::size_t LoadedCount() const noexcept
        {
            return Next_;
        }
        [[nodiscard]] const ExtensionMetadata* NextCandidate() const& noexcept
        {
            if (Failed_ || Next_ >= Plan_.Order().size())
                return nullptr;
            const auto index = Plan_.Order()[Next_];
            return index < Plan_.Candidates().size() ? &Plan_.Candidates()[index] : nullptr;
        }
        const ExtensionMetadata* NextCandidate() const&& = delete;

        [[nodiscard]] std::expected<PreparedNativeArtifact, SNativeLoadFailure>
        PrepareNext(const std::filesystem::path& path,
                    SNativeEnvironmentPolicy environment) noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            if (auto gate = Gate(); !gate)
                return std::unexpected(gate.error());
            const BusyScope busy{Busy_};
            const auto& candidate = *NextCandidate();
            if (!environment.Evaluate ||
                !environment.Evaluate(ENativeEnvironmentStage::Prepare, candidate, path,
                                      environment.Context))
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
                return PreparedNativeArtifact{std::move(*metadata), path, std::move(*file)};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(detail::NativeFailure(Preparation, ResourceExhausted));
            }
        }

        // Takes ownership of preparation even on refusal. Re-evaluates trust
        // using actual verified digest plus independently observed metadata.
        [[nodiscard]] std::expected<LoadedNativeModule, SNativeLoadFailure>
        LoadNext(PreparedNativeArtifact prepared, const ExtensionMetadata& observed,
                 STrustPolicy trust, SNativeEnvironmentPolicy environment) noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            if (auto gate = Gate(); !gate)
                return std::unexpected(gate.error());
            const BusyScope busy{Busy_};
            const auto& candidate = *NextCandidate();
            if (!prepared.HasValue() || !candidate.Matches(prepared.Metadata_))
                return std::unexpected(detail::NativeFailure(Selection, CandidateMismatch));
            if (!environment.Evaluate ||
                !environment.Evaluate(ENativeEnvironmentStage::Load, candidate, prepared.Path_,
                                      environment.Context))
                return std::unexpected(detail::NativeFailure(Environment, EnvironmentRefused));

            auto clone = candidate.Clone();
            if (!clone)
                return std::unexpected(detail::NativeFailure(Trust, ResourceExhausted));
            const auto assessment = TrustAssessment::Evaluate(
                std::move(*clone), {&observed, prepared.File_.Digest()}, trust);
            if (!assessment.IsApproved())
                return std::unexpected(detail::NativeFailure(Trust, TrustRefused));
            if (auto protection = prepared.File_.Check(); !protection)
                return std::unexpected(protection.error());

            auto* slot = detail::NativeRetention().Reserve(prepared.File_.Size());
            if (!slot)
                return std::unexpected(detail::NativeFailure(Retention, RetentionLimit));
            // No rollback claim. Any attempted load poisons the session until
            // successful negotiation; native references are never released here.
            Failed_ = true;
            auto module = prepared.File_.Load();
            if (!module)
            {
                slot->File = prepared.File_.Release();
                return std::unexpected(module.error());
            }
            slot->Module = *module;
            auto query = prepared.File_.Query(*module);
            slot->File = prepared.File_.Release();
            if (!query)
                return std::unexpected(query.error());
            auto negotiated = abi::NegotiateAbi(*query, candidate.AbiVersions());
            if (!negotiated)
            {
                auto failure = detail::NativeFailure(Abi, AbiFailure);
                failure.AbiFailure = negotiated.error();
                return std::unexpected(failure);
            }
            ++Next_;
            Failed_ = false;
            return LoadedNativeModule{std::move(prepared.Metadata_), *module,
                                      negotiated->Descriptor, slot};
        }

    private:
        friend class ActivationCoordinator;
        friend class NativePublication;
        friend class NativeLifetime;
        struct BusyScope
        {
            explicit BusyScope(bool& value) noexcept : Value(value)
            {
                Value = true;
            }
            ~BusyScope()
            {
                Value = false;
            }
            BusyScope(const BusyScope&) = delete;
            BusyScope& operator=(const BusyScope&) = delete;
            bool& Value;
        };

        [[nodiscard]] std::expected<void, SNativeLoadFailure> Gate() const noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            if (Busy_)
                return std::unexpected(detail::NativeFailure(Selection, Busy));
            if (Failed_)
                return std::unexpected(detail::NativeFailure(Selection, SessionFailed));
            const auto* candidate = NextCandidate();
            if (!candidate)
                return std::unexpected(detail::NativeFailure(Selection, NoNextCandidate));
            if (!candidate->HasValue())
                return std::unexpected(detail::NativeFailure(Selection, InvalidCandidate));
            if (!std::ranges::any_of(candidate->AbiVersions(), abi::IsKnownAbiVersion))
                return std::unexpected(detail::NativeFailure(Selection, UnsupportedAbi));
            return {};
        }

        DependencyPlan Plan_;
        std::size_t Next_ = 0;
        bool Busy_ = false;
        bool Failed_ = false;
    };
} // namespace ue::extension
