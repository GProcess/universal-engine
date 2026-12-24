#pragma once

#include <ue/abi/Activation.h>
#include <ue/extension/NativeLoader.hpp>

#include <atomic>
#include <bit>
#include <memory>
#include <type_traits>

namespace ue::extension
{
    static_assert(sizeof(ue_activation_descriptor) == UE_ACTIVATION_DESCRIPTOR_V1_SIZE);
    static_assert(std::is_standard_layout_v<ue_activation_descriptor>);

    enum class EActivationState
    {
        Loaded = 1,
        Activating,
        Active,
        ActivationFailed,
        Quiescing,
        Deactivating,
        Retired,
        RemovalFailed
    };

    enum class EActivationReason
    {
        Busy,
        NotLoaded,
        InvalidState,
        DependencyInactive,
        ResourceExhausted,
        TrustRefused,
        AuthorityRefused,
        InterfaceUnavailable,
        InvalidInterface,
        InitializationFailed
    };

    enum class EActivationCleanup
    {
        NotRequired,
        Confirmed,
        Unconfirmed
    };

    struct SActivationFailure
    {
        EActivationReason Reason;
        bool Attempted = false;
        EActivationCleanup Cleanup = EActivationCleanup::NotRequired;
        ue_abi_status Status = UE_ABI_OK;
        ue_abi_status CleanupStatus = UE_ABI_OK;
    };

    // Trusted host authorization and environment attestation. Not an authority
    // grant to the producer. Conditions must hold for the entire native call.
    using ActivationAuthorization = bool (*)(const ExtensionMetadata&, void*) noexcept;
    struct SActivationPolicy
    {
        ActivationAuthorization Authorize = nullptr;
        void* Context = nullptr;
    };

    namespace detail
    {
        template <typename Function>
        [[nodiscard]] Function ActivationSymbol(NativeModuleHandle module,
                                                const char* name) noexcept
        {
#if defined(_WIN32)
            const auto symbol = ::GetProcAddress(module, name);
            HMODULE owner = nullptr;
            if (!symbol ||
                !::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                          GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      std::bit_cast<LPCWSTR>(symbol), &owner) ||
                owner != module)
                return nullptr;
            return std::bit_cast<Function>(symbol);
#elif defined(__linux__)
            struct link_map* map = nullptr;
            if (::dlinfo(module, RTLD_DI_LINKMAP, &map) != 0 || !map)
                return nullptr;
            ::dlerror();
            void* symbol = ::dlsym(module, name);
            if (::dlerror() || !symbol)
                return nullptr;
            Dl_info info{};
            if (::dladdr(symbol, &info) == 0 || reinterpret_cast<std::uintptr_t>(info.dli_fbase) !=
                                                    static_cast<std::uintptr_t>(map->l_addr))
                return nullptr;
            return std::bit_cast<Function>(symbol);
#else
            (void)module;
            (void)name;
            return nullptr;
#endif
        }
    } // namespace detail

    // Owns one exact plan through its loader. The coordinator is the logical
    // noncopyable instance token owner; no producer pointer escapes. Keep it
    // alive while instances are in use. NativeLifetime controls explicit removal.
    class ActivationCoordinator final
    {
    public:
        explicit ActivationCoordinator(DependencyPlan plan) noexcept : Loader_(std::move(plan))
        {
        }
        ActivationCoordinator(const ActivationCoordinator&) = delete;
        ActivationCoordinator& operator=(const ActivationCoordinator&) = delete;
        ActivationCoordinator(ActivationCoordinator&&) = delete;
        ActivationCoordinator& operator=(ActivationCoordinator&&) = delete;

        [[nodiscard]] std::optional<EActivationState> State(std::size_t index) const noexcept
        {
            if (index >= Slots_.size())
                return std::nullopt;
            const auto value = Slots_[index].State.load(std::memory_order_acquire);
            if (value == 0)
                return std::nullopt;
            return static_cast<EActivationState>(value);
        }

        [[nodiscard]] std::expected<PreparedNativeArtifact, SNativeLoadFailure>
        PrepareNext(const std::filesystem::path& path,
                    SNativeEnvironmentPolicy environment) noexcept
        {
            const BusyScope scope{Busy_};
            if (!scope.Acquired)
                return std::unexpected(
                    detail::NativeFailure(ENativeLoadPhase::Selection, ENativeLoadReason::Busy));
            if (RemovalStarted_)
                return std::unexpected(detail::NativeFailure(ENativeLoadPhase::Selection,
                                                             ENativeLoadReason::SessionFailed));
            return Loader_.PrepareNext(path, environment);
        }

        // Returns the canonical candidate index, never a module or instance pointer.
        [[nodiscard]] std::expected<std::size_t, SNativeLoadFailure>
        LoadNext(PreparedNativeArtifact prepared, const ExtensionMetadata& observed,
                 STrustPolicy trust, SNativeEnvironmentPolicy environment) noexcept
        {
            const BusyScope scope{Busy_};
            if (!scope.Acquired)
                return std::unexpected(
                    detail::NativeFailure(ENativeLoadPhase::Selection, ENativeLoadReason::Busy));
            if (RemovalStarted_)
                return std::unexpected(detail::NativeFailure(ENativeLoadPhase::Selection,
                                                             ENativeLoadReason::SessionFailed));
            return LoadNextLocked(std::move(prepared), observed, trust, environment);
        }

        [[nodiscard]] std::expected<void, SActivationFailure>
        Activate(std::size_t index, const SHostEvidence& evidence, STrustPolicy trust,
                 SActivationPolicy policy) noexcept
        {
            using enum EActivationReason;
            const BusyScope scope{Busy_};
            if (!scope.Acquired)
                return std::unexpected(SActivationFailure{Busy});
            if (index >= Slots_.size() || !Slots_[index].Module)
                return std::unexpected(SActivationFailure{NotLoaded});
            auto& slot = Slots_[index];
            if (State(index) != EActivationState::Loaded)
                return std::unexpected(SActivationFailure{InvalidState});
            for (const auto& relation : Loader_.Plan_.Relations())
                if (relation.Source == index && State(relation.Target) != EActivationState::Active)
                    return std::unexpected(SActivationFailure{DependencyInactive});

            auto* retained = slot.Module->Retained_;
            if (!retained || retained->Module != slot.Module->Module_ || retained->Instance)
                return std::unexpected(SActivationFailure{InvalidState});

            auto candidate = slot.Module->Metadata().Clone();
            if (!candidate)
                return std::unexpected(SActivationFailure{ResourceExhausted});
            if (!TrustAssessment::Evaluate(std::move(*candidate), evidence, trust).IsApproved())
                return std::unexpected(SActivationFailure{TrustRefused});
            if (!policy.Authorize || !policy.Authorize(slot.Module->Metadata(), policy.Context))
                return std::unexpected(SActivationFailure{AuthorityRefused});

            // Symbol resolution may execute native resolver code (e.g. ELF IFUNC).
            // Treat it conservatively as the start of the attempt.
            SetState(slot, EActivationState::Activating);
            const auto module = slot.Module->Module_;
            const auto query = detail::ActivationSymbol<ue_activation_query_fn>(
                module, "ue_extension_activation_query");
            const auto initialize = detail::ActivationSymbol<ue_activation_initialize_fn>(
                module, "ue_extension_activation_initialize");
            const auto cleanup = detail::ActivationSymbol<ue_activation_cleanup_fn>(
                module, "ue_extension_activation_cleanup");
            if (!query || !initialize || !cleanup)
                return Fail(slot, {InterfaceUnavailable, true, EActivationCleanup::Unconfirmed});

            ue_activation_descriptor descriptor{};
            const auto status = query(UE_ACTIVATION_ABI_MAJOR, UE_ACTIVATION_ABI_MINOR,
                                      UE_ACTIVATION_DESCRIPTOR_V1_SIZE, &descriptor);
            if (status != UE_ABI_OK || descriptor.struct_size != UE_ACTIVATION_DESCRIPTOR_V1_SIZE ||
                descriptor.abi_major != UE_ACTIVATION_ABI_MAJOR ||
                descriptor.abi_minor != UE_ACTIVATION_ABI_MINOR)
                return Fail(slot,
                            {InvalidInterface, true, EActivationCleanup::Unconfirmed, status});

            void* instance = nullptr;
            const auto initialized = initialize(&instance);
            retained->Instance = instance;
            if (initialized != UE_ABI_OK || !instance)
            {
                const auto cleaned = cleanup(instance);
                if (cleaned == UE_ABI_OK)
                    retained->Instance = nullptr;
                return Fail(slot, {InitializationFailed, true,
                                   cleaned == UE_ABI_OK ? EActivationCleanup::Confirmed
                                                        : EActivationCleanup::Unconfirmed,
                                   initialized, cleaned});
            }

            SetState(slot, EActivationState::Active);
            return {};
        }

    private:
        friend class NativePublication;
        friend class NativeLifetime;
        friend class ExtensionLoading;

        // Both direct and extension-provided paths hold the coordinator gate.
        [[nodiscard]] std::expected<std::size_t, SNativeLoadFailure>
        LoadNextLocked(PreparedNativeArtifact prepared, const ExtensionMetadata& observed,
                       STrustPolicy trust, SNativeEnvironmentPolicy environment) noexcept
        {
            const auto position = Loader_.LoadedCount();
            auto loaded = Loader_.LoadNext(std::move(prepared), observed, trust, environment);
            if (!loaded)
                return std::unexpected(loaded.error());
            const auto index = Loader_.Plan_.Order()[position];
            auto& slot = Slots_[index];
            slot.Module.emplace(std::move(*loaded));
            SetState(slot, EActivationState::Loaded);
            return index;
        }

        struct SSlot
        {
            std::optional<LoadedNativeModule> Module;
            std::atomic<int> State{0};
            // Created only when a tracked lease is requested; the owner keeps
            // one reference. Once quiescing, the count can only decrease.
            std::shared_ptr<const unsigned char> LeaseAnchor;
            std::atomic_bool UntrackedBorrow{false};
        };

        struct BusyScope
        {
            explicit BusyScope(std::atomic_flag& flag) noexcept
                : Flag(flag), Acquired(!flag.test_and_set(std::memory_order_acquire))
            {
            }
            ~BusyScope()
            {
                if (Acquired)
                    Flag.clear(std::memory_order_release);
            }
            BusyScope(const BusyScope&) = delete;
            BusyScope& operator=(const BusyScope&) = delete;
            std::atomic_flag& Flag;
            const bool Acquired;
        };

        static void SetState(SSlot& slot, EActivationState state) noexcept
        {
            slot.State.store(static_cast<int>(state), std::memory_order_release);
        }

        static std::unexpected<SActivationFailure> Fail(SSlot& slot,
                                                        SActivationFailure failure) noexcept
        {
            SetState(slot, EActivationState::ActivationFailed);
            return std::unexpected(failure);
        }

        NativeLoader Loader_;
        std::array<SSlot, MaxDependencyCandidates> Slots_{};
        std::atomic_flag Busy_{};
        // Publication owner construction/destruction is externally serialized.
        NativePublication* Publications_ = nullptr;
        bool RemovalStarted_ = false;
    };
} // namespace ue::extension
