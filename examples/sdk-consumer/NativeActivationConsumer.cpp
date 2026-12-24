#include <ue/extension/Activation.hpp>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <latch>
#include <memory>
#include <string>
#include <thread>
#include <type_traits>

#if defined(UE_NATIVE_ACTIVATION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new>
#elif defined(UE_NATIVE_ACTIVATION_BENCHMARK)
#include <chrono>
#endif

namespace
{
    using namespace ue::extension;
    using enum EActivationReason;
    using enum EActivationState;
    static_assert(!std::is_copy_constructible_v<ActivationCoordinator>);
    static_assert(!std::is_move_constructible_v<ActivationCoordinator>);

    ETrustDecision Approve(const ExtensionMetadata&, const SHostEvidence&, void*) noexcept
    {
        return ETrustDecision::Approved;
    }

    bool Environment(ENativeEnvironmentStage, const ExtensionMetadata&,
                     const std::filesystem::path&, void*) noexcept
    {
        return true;
    }

    bool Authorize(const ExtensionMetadata&, void*) noexcept
    {
        return true;
    }

    [[maybe_unused]] bool Refuse(const ExtensionMetadata&, void*) noexcept
    {
        return false;
    }

    [[maybe_unused]] ETrustDecision Deny(const ExtensionMetadata&, const SHostEvidence&,
                                         void*) noexcept
    {
        return ETrustDecision::Denied;
    }

    std::string Marker(const std::filesystem::path& path)
    {
        std::ifstream input{path, std::ios::binary};
        return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    }

    constexpr STrustPolicy Trust{&Approve, nullptr};
    constexpr SNativeEnvironmentPolicy NativeEnvironment{&Environment, nullptr};
    constexpr SActivationPolicy Policy{&Authorize, nullptr};

    ExtensionMetadata Metadata(std::string_view id, std::string_view digest,
                               std::span<const SDependencyDeclaration> dependencies = {})
    {
        constexpr std::array versions{ue::abi::AbiV1};
        auto metadata = ExtensionMetadata::Create(2, id, {1, 0, 0}, versions, digest, dependencies);
        if (!metadata)
            std::abort();
        return std::move(*metadata);
    }

    SHostEvidence Evidence(const ExtensionMetadata& metadata)
    {
        return {&metadata, metadata.DeclaredSha256()};
    }

    TrustAssessment Assess(const ExtensionMetadata& metadata)
    {
        auto copy = metadata.Clone();
        if (!copy)
            std::abort();
        return TrustAssessment::Evaluate(std::move(*copy), Evidence(metadata), Trust);
    }

    DependencyPlan Resolve(std::span<const TrustAssessment> assessments)
    {
        auto plan = DependencyPlan::Resolve(assessments);
        if (!plan)
            std::abort();
        return std::move(*plan);
    }

    std::size_t Load(ActivationCoordinator& coordinator, const std::filesystem::path& path,
                     const ExtensionMetadata& metadata)
    {
        auto prepared = coordinator.PrepareNext(path, NativeEnvironment);
        if (!prepared)
            std::abort();
        auto loaded =
            coordinator.LoadNext(std::move(*prepared), metadata, Trust, NativeEnvironment);
        if (!loaded)
            std::abort();
        return *loaded;
    }

    bool ErrorIs(const std::expected<void, SActivationFailure>& result, EActivationReason reason,
                 bool attempted = false,
                 EActivationCleanup cleanup = EActivationCleanup::NotRequired)
    {
        return !result && result.error().Reason == reason &&
               result.error().Attempted == attempted && result.error().Cleanup == cleanup;
    }

    struct SReentrant
    {
        ActivationCoordinator& Coordinator;
        const ExtensionMetadata& Metadata;
        std::size_t Index;
        bool Refused = false;
    };

    bool Reentrant(const ExtensionMetadata&, void* context) noexcept
    {
        auto& state = *static_cast<SReentrant*>(context);
        state.Refused = ErrorIs(
            state.Coordinator.Activate(state.Index, Evidence(state.Metadata), Trust, Policy), Busy);
        return state.Refused;
    }

    [[maybe_unused]] bool Success(const std::filesystem::path& path, std::string_view digest,
                                  const std::filesystem::path& marker)
    {
        const auto before = Marker(marker);
        const std::array dependencies{
            SDependencyDeclaration{
                "demo.base", EDependencyKind::Required, {EVersionConstraint::Exact, {1, 0, 0}, {}}},
            SDependencyDeclaration{"demo.optional",
                                   EDependencyKind::Optional,
                                   {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
        auto base = Metadata("demo.base", digest);
        auto optional = Metadata("demo.optional", digest);
        auto dependent = Metadata("demo.dependent", digest, dependencies);
        const std::array assessments{Assess(dependent), Assess(base), Assess(optional)};
        const auto coordinatorOwner = std::make_unique<ActivationCoordinator>(Resolve(assessments));
        auto& coordinator = *coordinatorOwner;
        if (coordinator.State(0) ||
            !ErrorIs(coordinator.Activate(0, Evidence(base), Trust, Policy), NotLoaded))
            return false;
        const auto first = Load(coordinator, path, base);
        const auto opt = Load(coordinator, path, optional);
        const auto second = Load(coordinator, path, dependent);
        if (coordinator.State(first) != Loaded || coordinator.State(second) != Loaded ||
            coordinator.State(opt) != Loaded ||
            !ErrorIs(coordinator.Activate(second, Evidence(dependent), Trust, Policy),
                     DependencyInactive) ||
            !ErrorIs(coordinator.Activate(first, Evidence(base), {}, Policy), TrustRefused) ||
            !ErrorIs(coordinator.Activate(first, Evidence(dependent), Trust, Policy),
                     TrustRefused) ||
            !ErrorIs(coordinator.Activate(first, Evidence(base), Trust, {}), AuthorityRefused) ||
            !ErrorIs(coordinator.Activate(first, Evidence(base), {&Deny, nullptr}, Policy),
                     TrustRefused) ||
            !ErrorIs(coordinator.Activate(first, Evidence(base), Trust, {&Refuse, nullptr}),
                     AuthorityRefused) ||
            !ErrorIs(coordinator.Activate(first, {&base, {}}, Trust, Policy), TrustRefused) ||
            coordinator.State(first) != Loaded || Marker(marker) != before)
            return false;
        SReentrant reentrant{coordinator, base, first};
        if (!coordinator.Activate(first, Evidence(base), Trust, {&Reentrant, &reentrant}) ||
            !reentrant.Refused || coordinator.State(first) != Active ||
            Marker(marker) != before + "QI" ||
            !ErrorIs(coordinator.Activate(first, Evidence(base), Trust, Policy), InvalidState) ||
            !ErrorIs(coordinator.Activate(second, Evidence(dependent), Trust, Policy),
                     DependencyInactive) ||
            !coordinator.Activate(opt, Evidence(optional), Trust, Policy) ||
            !coordinator.Activate(second, Evidence(dependent), Trust, Policy))
            return false;
        return coordinator.State(second) == Active && Marker(marker) == before + "QIQIQI";
    }

    [[maybe_unused]] bool Failure(const std::filesystem::path& path, std::string_view digest,
                                  EActivationReason reason, EActivationCleanup cleanup,
                                  const std::filesystem::path& marker, std::string_view events,
                                  ue_abi_status status = UE_ABI_OK,
                                  ue_abi_status cleanupStatus = UE_ABI_OK)
    {
        const auto before = Marker(marker);
        auto metadata = Metadata("demo.failure", digest);
        const std::array assessments{Assess(metadata)};
        const auto coordinatorOwner = std::make_unique<ActivationCoordinator>(Resolve(assessments));
        auto& coordinator = *coordinatorOwner;
        const auto index = Load(coordinator, path, metadata);
        const auto result = coordinator.Activate(index, Evidence(metadata), Trust, Policy);
        return ErrorIs(result, reason, true, cleanup) && result.error().Status == status &&
               result.error().CleanupStatus == cleanupStatus &&
               coordinator.State(index) == ActivationFailed &&
               ErrorIs(coordinator.Activate(index, Evidence(metadata), Trust, Policy),
                       InvalidState) &&
               Marker(marker) == before + std::string{events};
    }

    struct SBlockingPolicy
    {
        std::latch Entered{1};
        std::latch Proceed{1};
    };

    bool Block(const ExtensionMetadata&, void* context) noexcept
    {
        auto& gate = *static_cast<SBlockingPolicy*>(context);
        gate.Entered.count_down();
        gate.Proceed.wait();
        return true;
    }

    [[maybe_unused]] bool Concurrent(const std::filesystem::path& path, std::string_view digest,
                                     const std::filesystem::path& marker)
    {
        const auto before = Marker(marker);
        auto metadata = Metadata("demo.concurrent", digest);
        const std::array assessments{Assess(metadata)};
        const auto coordinatorOwner = std::make_unique<ActivationCoordinator>(Resolve(assessments));
        auto& coordinator = *coordinatorOwner;
        const auto index = Load(coordinator, path, metadata);
        SBlockingPolicy gate;
        bool activated = false;
        std::thread worker{
            [&]
            {
                activated = coordinator.Activate(index, Evidence(metadata), Trust, {&Block, &gate})
                                .has_value();
            }};
        gate.Entered.wait();
        const bool refused =
            coordinator.State(index) == Loaded &&
            ErrorIs(coordinator.Activate(index, Evidence(metadata), Trust, Policy), Busy) &&
            Marker(marker) == before;
        gate.Proceed.count_down();
        worker.join();
        return refused && activated && coordinator.State(index) == Active &&
               Marker(marker) == before + "QI";
    }

#if defined(UE_NATIVE_ACTIVATION_BENCHMARK) || defined(UE_NATIVE_ACTIVATION_ALLOCATION_BENCHMARK)
    // Reference: manually orchestrate the single-candidate protocol using the
    // same protected loader and symbol provenance checks; setup is not timed.
    detail::SRetainedNativeAttempt* LoadReference(const std::filesystem::path& path,
                                                  const ExtensionMetadata& metadata)
    {
        auto file = detail::NativeFile::Prepare(path);
        if (!file || file->Digest() != metadata.DeclaredSha256() || !file->Check())
            std::abort();
        auto* slot = detail::NativeRetention().Reserve(file->Size());
        if (!slot)
            std::abort();
        auto module = file->Load();
        if (!module)
            std::abort();
        slot->Module = *module;
        auto query = file->Query(*module);
        slot->File = file->Release();
        if (!query || !ue::abi::NegotiateAbi(*query, metadata.AbiVersions()))
            std::abort();
        return slot;
    }

    bool ReferenceActivate(detail::SRetainedNativeAttempt& retained,
                           const ExtensionMetadata& metadata)
    {
        const auto module = retained.Module;
        auto candidate = metadata.Clone();
        if (!candidate ||
            !TrustAssessment::Evaluate(std::move(*candidate), Evidence(metadata), Trust)
                 .IsApproved() ||
            !Policy.Authorize(metadata, Policy.Context))
            return false;
        const auto query = detail::ActivationSymbol<ue_activation_query_fn>(
            module, "ue_extension_activation_query");
        const auto initialize = detail::ActivationSymbol<ue_activation_initialize_fn>(
            module, "ue_extension_activation_initialize");
        const auto cleanup = detail::ActivationSymbol<ue_activation_cleanup_fn>(
            module, "ue_extension_activation_cleanup");
        if (!query || !initialize || !cleanup)
            return false;
        ue_activation_descriptor descriptor{};
        if (query(UE_ACTIVATION_ABI_MAJOR, UE_ACTIVATION_ABI_MINOR,
                  UE_ACTIVATION_DESCRIPTOR_V1_SIZE, &descriptor) != UE_ABI_OK ||
            descriptor.struct_size != UE_ACTIVATION_DESCRIPTOR_V1_SIZE ||
            descriptor.abi_major != UE_ACTIVATION_ABI_MAJOR ||
            descriptor.abi_minor != UE_ACTIVATION_ABI_MINOR)
            return false;
        void* instance = nullptr;
        const auto status = initialize(&instance);
        retained.Instance = instance;
        if (status != UE_ABI_OK || !instance)
        {
            if (cleanup(instance) == UE_ABI_OK)
                retained.Instance = nullptr;
            return false;
        }
        return true;
    }

    struct SMeasurements
    {
        std::array<double, 7> Time{};
        std::uint64_t Allocations = 0;
        std::uint64_t Bytes = 0;
        std::uint64_t Releases = 0;
        std::uint64_t Attempts = 0;
    };

    template <typename Operation>
    bool Measure(Operation operation, SMeasurements& result, std::size_t sample)
    {
#if defined(UE_NATIVE_ACTIVATION_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        bool success = false;
        {
            const ue::benchmarks::AllocationScope scope{stats};
            success = operation();
        }
        result.Allocations += stats.Allocations;
        result.Bytes += stats.RequestedBytes;
        result.Releases += stats.Deallocations;
        if (sample != 0 && result.Attempts != stats.Attempts)
            return false;
        result.Attempts = stats.Attempts;
        return success && stats.Allocations == stats.Deallocations;
#else
        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        const bool success = operation();
        const auto end = Clock::now();
        result.Time[sample] = std::chrono::duration<double, std::micro>(end - start).count();
        return success && result.Time[sample] > 0;
#endif
    }

    void Report(std::string_view name, SMeasurements& result)
    {
#if defined(UE_NATIVE_ACTIVATION_ALLOCATION_BENCHMARK)
        std::cout << name << ": 7 activations, C++ allocations " << result.Allocations << ", bytes "
                  << result.Bytes << ", releases " << result.Releases << '\n';
#else
        std::ranges::sort(result.Time);
        std::cout << name << " activation min/median/max (us): " << result.Time.front() << '/'
                  << result.Time[3] << '/' << result.Time.back() << '\n';
#endif
    }

    bool Benchmark(const std::filesystem::path& path, std::string_view digest,
                   const std::filesystem::path& marker)
    {
        const auto before = Marker(marker);
        auto metadata = Metadata("demo.activation.benchmark.long_identity_for_allocation", digest);
        SMeasurements reference{}, engine{};
        for (std::size_t sample = 0; sample < engine.Time.size(); ++sample)
        {
            const std::array assessments{Assess(metadata)};
            ActivationCoordinator coordinator{Resolve(assessments)};
            const auto index = Load(coordinator, path, metadata);
            const auto module = LoadReference(path, metadata);
            const auto measureEngine = [&]
            {
                return Measure(
                    [&]
                    {
                        return coordinator.Activate(index, Evidence(metadata), Trust, Policy)
                            .has_value();
                    },
                    engine, sample);
            };
            const auto measureReference = [&]
            {
                return Measure([&] { return ReferenceActivate(*module, metadata); }, reference,
                               sample);
            };
            const bool success = sample % 2 == 0 ? measureReference() && measureEngine()
                                                 : measureEngine() && measureReference();
            if (!success || coordinator.State(index) != Active)
                return false;
        }
        Report("Reference", reference);
        Report("Universal Engine", engine);
        std::string expected = before;
        for (std::size_t sample = 0; sample < engine.Time.size() * 2; ++sample)
            expected += "QI";
        if (Marker(marker) != expected)
            return false;
#if defined(UE_NATIVE_ACTIVATION_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope scope{control};
            void* allocation = ::operator new(64);
            ::operator delete(allocation);
        }
        if (control.Allocations != 1 || control.Deallocations != 1 || engine.Attempts == 0 ||
            engine.Allocations != reference.Allocations || engine.Bytes != reference.Bytes)
            return false;
        const auto attempts = engine.Attempts;
        for (std::uint64_t attempt = 1; attempt <= attempts; ++attempt)
        {
            const std::array assessments{Assess(metadata)};
            ActivationCoordinator coordinator{Resolve(assessments)};
            const auto index = Load(coordinator, path, metadata);
            ue::benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = attempt;
            bool refused = false;
            {
                const ue::benchmarks::AllocationScope scope{stats};
                refused = ErrorIs(coordinator.Activate(index, Evidence(metadata), Trust, Policy),
                                  ResourceExhausted);
            }
            if (!refused || coordinator.State(index) != Loaded || stats.Attempts != attempt ||
                stats.Allocations != stats.Deallocations || Marker(marker) != expected ||
                !coordinator.Activate(index, Evidence(metadata), Trust, Policy))
                return false;
            expected += "QI";
            if (Marker(marker) != expected)
                return false;
        }
        std::cout << "Injected pre-attempt allocation failures: " << attempts << '/' << attempts
                  << '\n';
#endif
        return true;
    }
#endif
} // namespace

int main(int argc, char** argv)
{
    if (argc != 22)
        return 1;
    const std::filesystem::path marker{argv[21]};
#if defined(UE_NATIVE_ACTIVATION_BENCHMARK) || defined(UE_NATIVE_ACTIVATION_ALLOCATION_BENCHMARK)
    const bool success = Benchmark(argv[1], argv[2], marker);
#else
    using enum EActivationCleanup;
    const bool success =
        Success(argv[1], argv[2], marker) && Concurrent(argv[1], argv[2], marker) &&
        Failure(argv[3], argv[4], InterfaceUnavailable, Unconfirmed, marker, "") &&
        Failure(argv[5], argv[6], InvalidInterface, Unconfirmed, marker, "Q") &&
        Failure(argv[7], argv[8], InitializationFailed, Confirmed, marker, "QIC",
                UE_ABI_INTERNAL_ERROR) &&
        Failure(argv[9], argv[10], InitializationFailed, Unconfirmed, marker, "QIC",
                UE_ABI_INTERNAL_ERROR, UE_ABI_INTERNAL_ERROR) &&
        Failure(argv[11], argv[12], InvalidInterface, Unconfirmed, marker, "Q") &&
        Failure(argv[13], argv[14], InitializationFailed, Confirmed, marker, "QIC") &&
        Failure(argv[15], argv[16], InvalidInterface, Unconfirmed, marker, "Q", 999) &&
        Failure(argv[17], argv[18], InvalidInterface, Unconfirmed, marker, "Q",
                UE_ABI_INTERNAL_ERROR) &&
        Failure(argv[19], argv[20], InitializationFailed, Confirmed, marker, "QIC",
                UE_ABI_RESOURCE_EXHAUSTED);
#endif
    std::cout << "Native activation: " << (success ? "OK" : "FAILED") << '\n';
    return success ? 0 : 1;
}
