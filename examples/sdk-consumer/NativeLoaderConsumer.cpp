#include <ue/extension/NativeLoader.hpp>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

#if defined(UE_NATIVE_LOADER_BENCHMARK) || defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK)
#include "NativeLoaderReference.hpp"
#endif
#if defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new>
#elif defined(UE_NATIVE_LOADER_BENCHMARK)
#include <chrono>
#include <ratio>
#endif

namespace
{
    using namespace ue;
    using namespace ue::extension;
    using enum ENativeLoadReason;
    constexpr std::array Abi{abi::AbiV1};
    constexpr std::string_view WrongDigest =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

    static_assert(!std::is_copy_constructible_v<PreparedNativeArtifact>);
    static_assert(!std::is_copy_constructible_v<LoadedNativeModule>);
    static_assert(!std::is_copy_constructible_v<NativeLoader>);

    ETrustDecision Approve(const ExtensionMetadata&, const SHostEvidence&, void*) noexcept
    {
        return ETrustDecision::Approved;
    }

    // Test harness only: CMake built these exact fixtures in a host-controlled
    // build directory, computed their hashes and launches a fresh process.
    // Production hosts must independently establish the documented environment.
    bool TestEnvironment(ENativeEnvironmentStage, const ExtensionMetadata&,
                         const std::filesystem::path&, void*) noexcept
    {
        return true;
    }

    constexpr STrustPolicy Trust{&Approve, nullptr};
    constexpr SNativeEnvironmentPolicy Environment{&TestEnvironment, nullptr};

    ExtensionMetadata Metadata(std::string_view id, std::string_view digest,
                               std::span<const SDependencyDeclaration> dependencies = {},
                               std::span<const abi::SAbiVersion> versions = Abi)
    {
        auto result = ExtensionMetadata::Create(2, id, {1, 0, 0}, versions, digest, dependencies);
        if (!result)
            std::abort();
        return std::move(*result);
    }

    TrustAssessment Assess(const ExtensionMetadata& observed)
    {
        auto copy = observed.Clone();
        if (!copy)
            std::abort();
        return TrustAssessment::Evaluate(std::move(*copy), {&observed, observed.DeclaredSha256()},
                                         Trust);
    }

    DependencyPlan Plan(const ExtensionMetadata& observed)
    {
        const std::array assessments{Assess(observed)};
        auto result = DependencyPlan::Resolve(assessments);
        if (!result)
            std::abort();
        return std::move(*result);
    }

    template <typename T>
    bool ErrorIs(const std::expected<T, SNativeLoadFailure>& result, ENativeLoadReason reason,
                 bool attempted = false)
    {
        if (!result && result.error().Reason == reason &&
            result.error().NativeCodeMayHaveRun() == attempted)
            return true;
        if (!result)
            std::cerr << "Unexpected failure: phase " << static_cast<int>(result.error().Phase)
                      << ", reason " << static_cast<int>(result.error().Reason) << ", domain "
                      << static_cast<int>(result.error().Domain) << ", code "
                      << result.error().NativeCode << ", " << result.error().Diagnostic.data()
                      << '\n';
        else
            std::cerr << "Unexpected success\n";
        return false;
    }

    std::uintmax_t MarkerSize(const std::filesystem::path& marker)
    {
        std::error_code error;
        const auto size = std::filesystem::file_size(marker, error);
        return error ? 0 : size;
    }

    [[maybe_unused]] bool TestRefusals(const std::filesystem::path& good, std::string_view digest,
                                       const std::filesystem::path& marker)
    {
        auto observed = Metadata("demo.good", digest);
        NativeLoader loader{Plan(observed)};
        if (!ErrorIs(loader.PrepareNext(good, {}), EnvironmentRefused) ||
            !ErrorIs(loader.PrepareNext("relative.dll", Environment), InvalidPath))
            return false;
        auto wrong = Metadata("demo.wrong", WrongDigest);
        NativeLoader mismatch{Plan(wrong)};
        if (!ErrorIs(mismatch.PrepareNext(good, Environment), DigestMismatch))
            return false;
        const std::array unknown{abi::SAbiVersion{9, 0}};
        auto unsupported = Metadata("demo.unknown", digest, {}, unknown);
        NativeLoader unknownLoader{Plan(unsupported)};
        if (!ErrorIs(unknownLoader.PrepareNext(good, Environment), UnsupportedAbi))
            return false;
        auto preparation = loader.PrepareNext(good, Environment);
        if (!preparation)
            return ErrorIs(preparation, InvalidCandidate);
        if (!ErrorIs(loader.LoadNext(std::move(*preparation), observed, {}, Environment),
                     TrustRefused))
            return false;
        preparation = loader.PrepareNext(good, Environment);
        if (!preparation || !ErrorIs(loader.LoadNext(std::move(*preparation), observed, Trust, {}),
                                     EnvironmentRefused))
            return false;
        preparation = loader.PrepareNext(good, Environment);
        if (!preparation ||
            !ErrorIs(loader.LoadNext(std::move(*preparation), wrong, Trust, Environment),
                     TrustRefused))
            return false;
        preparation = loader.PrepareNext(good, Environment);
        if (!preparation ||
            !ErrorIs(mismatch.LoadNext(std::move(*preparation), wrong, Trust, Environment),
                     CandidateMismatch))
            return false;
        return MarkerSize(marker) == 0 && loader.LoadedCount() == 0;
    }

    [[maybe_unused]] bool TestLoad(const std::filesystem::path& good, std::string_view digest,
                                   const std::filesystem::path& marker)
    {
        const std::array required{SDependencyDeclaration{
            "demo.base", EDependencyKind::Required, {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
        auto base = Metadata("demo.base", digest);
        auto dependent = Metadata("demo.dependent", digest, required);
        const std::array assessments{Assess(dependent), Assess(base)};
        auto plan = DependencyPlan::Resolve(assessments);
        if (!plan)
            return false;
        NativeLoader loader{std::move(*plan)};
        if (!loader.NextCandidate() || loader.NextCandidate()->Id().Text() != "demo.base")
            return false;

        // A preparation is associated with its exact metadata, not merely a hash.
        auto unrelated = Metadata("demo.other", digest);
        NativeLoader other{Plan(unrelated)};
        auto wrong = other.PrepareNext(good, Environment);
        if (!wrong || !ErrorIs(loader.LoadNext(std::move(*wrong), unrelated, Trust, Environment),
                               CandidateMismatch))
            return false;
        // Test a fresh copy. On Linux mutate the source after sealing; the
        // immutable copy must still load. On Windows the held file denies write/delete.
        const auto copy = good.parent_path() / ("ue-loader-copy" + good.extension().string());
        std::filesystem::copy_file(good, copy, std::filesystem::copy_options::overwrite_existing);
        auto preparation = loader.PrepareNext(copy, Environment);
        if (!preparation)
        {
            return ErrorIs(preparation, InvalidCandidate);
        }
#if defined(_WIN32)
        HANDLE write = ::CreateFileW(copy.c_str(), GENERIC_WRITE,
                                     FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                     nullptr, OPEN_EXISTING, 0, nullptr);
        if (write != INVALID_HANDLE_VALUE)
        {
            ::CloseHandle(write);
            return false;
        }
        if (::GetLastError() != ERROR_SHARING_VIOLATION)
            return false;
#else
        {
            std::ofstream corrupt{copy, std::ios::binary | std::ios::trunc};
            corrupt << "replacement";
        }
#endif
        auto loaded = loader.LoadNext(std::move(*preparation), base, Trust, Environment);
        if (!loaded || !loaded->Descriptor() || MarkerSize(marker) != 1 ||
            loader.LoadedCount() != 1 || !loader.NextCandidate() ||
            loader.NextCandidate()->Id().Text() != "demo.dependent")
            return false;
        auto moved = std::move(*loaded);
        if (loaded->HasValue() || loaded->Descriptor() || !moved.HasValue())
            return false;
        auto second = loader.PrepareNext(good, Environment);
        if (!second)
            return false;
        auto next = loader.LoadNext(std::move(*second), dependent, Trust, Environment);
        if (!next || loader.LoadedCount() != 2 || loader.NextCandidate() ||
            !ErrorIs(loader.PrepareNext(good, Environment), NoNextCandidate))
            return false;
        return MarkerSize(marker) == 2;
    }

    [[maybe_unused]] bool TestPostLoadFailure(const std::filesystem::path& path,
                                              std::string_view digest, ENativeLoadReason reason,
                                              const std::filesystem::path& marker)
    {
        auto observed = Metadata("demo.failure", digest);
        NativeLoader loader{Plan(observed)};
        auto prepared = loader.PrepareNext(path, Environment);
        if (!prepared)
            return false;
        const auto before = MarkerSize(marker);
        const auto result = loader.LoadNext(std::move(*prepared), observed, Trust, Environment);
        return ErrorIs(result, reason, true) && MarkerSize(marker) == before + 1 &&
               loader.LoadedCount() == 0 &&
               ErrorIs(loader.PrepareNext(path, Environment), SessionFailed);
    }

    [[maybe_unused]] bool TestLimitsAndNativeError(const std::filesystem::path& invalid,
                                                   std::string_view digest,
                                                   const std::filesystem::path& marker)
    {
        auto observed = Metadata("demo.invalid", digest);
        NativeLoader loader{Plan(observed)};
        const auto missing =
            loader.PrepareNext(invalid.parent_path() / "ue-file-does-not-exist", Environment);
        if (missing || missing.error().NativeCodeMayHaveRun() ||
            missing.error().Domain == ENativeErrorDomain::None || missing.error().NativeCode == 0)
            return false;
        const auto oversized = invalid.parent_path() / "ue-oversized-fixture";
        {
            std::ofstream out{oversized, std::ios::binary};
            out << 'x';
        }
        std::filesystem::resize_file(oversized, MaxNativeArtifactBytes + 1);
        const auto tooLarge = loader.PrepareNext(oversized, Environment);
        std::filesystem::remove(oversized);
        if (!ErrorIs(tooLarge, ArtifactLimit))
            return false;

        // Isolated test of the actual retention budget, without executing 128 modules.
        detail::SNativeRetention slots;
        for (std::size_t i = 0; i < MaxNativeRetainedAttempts; ++i)
            if (!slots.Reserve(1))
                return false;
        if (slots.Reserve(1))
            return false;
        detail::SNativeRetention bytes;
        if (!bytes.Reserve(MaxNativeRetainedBytes) || bytes.Reserve(1))
            return false;

        auto prepared = loader.PrepareNext(invalid, Environment);
        if (!prepared)
            return false;
        const auto before = MarkerSize(marker);
        const auto result = loader.LoadNext(std::move(*prepared), observed, Trust, Environment);
        return ErrorIs(result, NativeFailure, true) &&
               result.error().Domain != ENativeErrorDomain::None && MarkerSize(marker) == before &&
               loader.LoadedCount() == 0 &&
               ErrorIs(loader.PrepareNext(invalid, Environment), SessionFailed);
    }

#if defined(UE_NATIVE_LOADER_BENCHMARK) || defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK)
    struct SMeasurements
    {
        std::array<double, 7> Preparation{};
        std::array<double, 7> Loading{};
        std::uint64_t Allocations = 0;
        std::uint64_t Bytes = 0;
        std::uint64_t Releases = 0;
    };

    template <typename Prepare, typename Load>
    bool MeasureOne(Prepare prepare, Load load, SMeasurements& measurements, std::size_t sample)
    {
#if defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK)
        (void)sample;
        benchmarks::SAllocationStats stats{};
        {
            const benchmarks::AllocationScope scope{stats};
            auto prepared = prepare();
            if (!prepared)
                return false;
            auto loaded = load(std::move(*prepared));
            if (!loaded || !loaded->Descriptor() || loaded->Descriptor()->abi_major != UE_ABI_MAJOR)
                return false;
        }
        measurements.Allocations += stats.Allocations;
        measurements.Bytes += stats.RequestedBytes;
        measurements.Releases += stats.Deallocations;
        return stats.Allocations == stats.Deallocations;
#else
        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        auto prepared = prepare();
        const auto middle = Clock::now();
        if (!prepared)
            return false;
        auto loaded = load(std::move(*prepared));
        const auto end = Clock::now();
        if (!loaded || !loaded->Descriptor() || loaded->Descriptor()->abi_major != UE_ABI_MAJOR)
            return false;
        measurements.Preparation[sample] =
            std::chrono::duration<double, std::micro>(middle - start).count();
        measurements.Loading[sample] =
            std::chrono::duration<double, std::micro>(end - middle).count();
        return measurements.Preparation[sample] > 0.0 && measurements.Loading[sample] > 0.0;
#endif
    }

    void Report(std::string_view name, SMeasurements& results)
    {
#if defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK)
        std::cout << name << ": 7 preparations and loads, C++ allocations: " << results.Allocations
                  << ", bytes: " << results.Bytes << ", deallocations: " << results.Releases
                  << '\n';
#else
        std::ranges::sort(results.Preparation);
        std::ranges::sort(results.Loading);
        std::cout << name << " preparation min/median/max (us): " << results.Preparation.front()
                  << '/' << results.Preparation[3] << '/' << results.Preparation.back() << '\n';
        std::cout << name << " load and ABI min/median/max (us): " << results.Loading.front() << '/'
                  << results.Loading[3] << '/' << results.Loading.back() << '\n';
#endif
    }

#if defined(_WIN32) && defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK) &&                            \
    defined(UE_ALLOCATION_FAILURE_INJECTION)
    bool WindowsAllocationRefusals(const std::filesystem::path& path,
                                    const ExtensionMetadata& observed,
                                    const std::filesystem::path& marker)
    {
        const auto copy = path.parent_path() /
                          ("ue-loader-allocation-refusal" + path.extension().string());
        std::filesystem::copy_file(path, copy, std::filesystem::copy_options::overwrite_existing);
        const auto before = MarkerSize(marker);
        NativeLoader loader{Plan(observed)};

        // Target only the newly heap-owned hashing chunk, not incidental path
        // or metadata allocations. A refusal must not load the fixture.
        benchmarks::SAllocationStats hash{};
        hash.FailOnBytes = 16384;
        const auto refusedPreparation = [&]
        {
            const benchmarks::AllocationScope tracking{hash};
            return loader.PrepareNext(copy, Environment);
        }();
        if (hash.InjectedFailures != 1 || !ErrorIs(refusedPreparation, ResourceExhausted) ||
            refusedPreparation.error().Phase != ENativeLoadPhase::Preparation ||
            MarkerSize(marker) != before)
            return false;

        // A successful retry also proves the preparation refusal is nonterminal.
        auto prepared = loader.PrepareNext(copy, Environment);
        if (!prepared)
            return false;

        // The module path buffer is allocated after native code may have run.
        // Preserve the retention/session-failure contract, not rollback.
        benchmarks::SAllocationStats query{};
        query.FailOnBytes = 32768 * sizeof(wchar_t);
        const auto refusedQuery = [&]
        {
            const benchmarks::AllocationScope tracking{query};
            return loader.LoadNext(std::move(*prepared), observed, Trust, Environment);
        }();
        if (query.InjectedFailures != 1 || !ErrorIs(refusedQuery, ResourceExhausted, true) ||
            refusedQuery.error().Phase != ENativeLoadPhase::Symbol ||
            MarkerSize(marker) != before + 1 ||
            !ErrorIs(loader.PrepareNext(copy, Environment), SessionFailed))
            return false;

        std::cout << "Windows native loader allocation refusals: 2/2 OK\n";
        return true;
    }
#endif

    bool Benchmark(const std::filesystem::path& path, std::string_view digest,
                   const std::filesystem::path& marker)
    {
#if defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK)
        benchmarks::SAllocationStats control{};
        {
            const benchmarks::AllocationScope scope{control};
            void* allocation = ::operator new(32);
            ::operator delete(allocation);
        }
        if (control.Allocations != 1 || control.RequestedBytes != 32 || control.Deallocations != 1)
            return false;
#endif
        SMeasurements reference{}, engine{};
        auto observed = Metadata("demo.benchmark", digest);
        for (std::size_t i = 0; i < 7; ++i)
        {
            NativeLoader loader{Plan(observed)};
            const auto referencePlan = Plan(observed);
            const auto& candidate = referencePlan.Candidates()[referencePlan.Order()[0]];
            const auto referenceCopy =
                path.parent_path() /
                ("ue-loader-reference-" + std::to_string(i) + path.extension().string());
            const auto engineCopy = path.parent_path() / ("ue-loader-engine-" + std::to_string(i) +
                                                          path.extension().string());
            std::filesystem::copy_file(path, referenceCopy,
                                       std::filesystem::copy_options::overwrite_existing);
            std::filesystem::copy_file(path, engineCopy,
                                       std::filesystem::copy_options::overwrite_existing);
            if (!MeasureOne(
                    [&]
                    { return benchmarks::ReferencePrepare(candidate, referenceCopy, Environment); },
                    [&](auto prepared)
                    {
                        return benchmarks::ReferenceLoad(std::move(prepared), candidate, observed,
                                                         Trust, Environment);
                    },
                    reference, i) ||
                !MeasureOne(
                    [&] { return loader.PrepareNext(engineCopy, Environment); }, [&](auto prepared)
                    { return loader.LoadNext(std::move(prepared), observed, Trust, Environment); },
                    engine, i))
                return false;
        }
        Report("Reference", reference);
        Report("Native loader", engine);
#if defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK)
        // The reference has equivalent one-candidate storage and security checks.
        if (engine.Allocations > reference.Allocations + 7 * 4)
            return false;
#endif
        if (MarkerSize(marker) != 14)
            return false;
#if defined(_WIN32) && defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK) &&                            \
    defined(UE_ALLOCATION_FAILURE_INJECTION)
        return WindowsAllocationRefusals(path, observed, marker);
#else
        return true;
#endif
    }
#endif
} // namespace

int main(int argc, char** argv)
{
    if (argc != 10)
        return EXIT_FAILURE;
    try
    {
        const std::filesystem::path good{argv[1]}, missing{argv[3]}, malformed{argv[5]},
            invalid{argv[7]}, marker{argv[9]};
#if defined(UE_NATIVE_LOADER_BENCHMARK) || defined(UE_NATIVE_LOADER_ALLOCATION_BENCHMARK)
        if (!Benchmark(good, argv[2], marker))
            return EXIT_FAILURE;
#else
        if (!TestRefusals(good, argv[2], marker) || !TestLoad(good, argv[2], marker) ||
            !TestPostLoadFailure(missing, argv[4], MissingSymbol, marker) ||
            !TestPostLoadFailure(malformed, argv[6], AbiFailure, marker) ||
            !TestLimitsAndNativeError(invalid, argv[8], marker))
            return EXIT_FAILURE;
#endif
        std::cout << "Native extension loading: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
