#include <ue/extension/NativeLoader.hpp>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

#if defined(UE_NATIVE_LOADER_BENCHMARK)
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
    { return ETrustDecision::Approved; }

    // Test harness only: CMake built these exact fixtures in a host-controlled
    // build directory, computed their hashes and launches a fresh process.
    // Production hosts must independently establish the documented environment.
    bool TestEnvironment(ENativeEnvironmentStage, const ExtensionMetadata&,
                         const std::filesystem::path&, void*) noexcept
    { return true; }

    constexpr STrustPolicy Trust{&Approve, nullptr};
    constexpr SNativeEnvironmentPolicy Environment{&TestEnvironment, nullptr};

    ExtensionMetadata Metadata(std::string_view id, std::string_view digest,
                               std::span<const SDependencyDeclaration> dependencies = {},
                               std::span<const abi::SAbiVersion> versions = Abi)
    {
        auto result = ExtensionMetadata::Create(2, id, {1, 0, 0}, versions, digest, dependencies);
        if (!result) std::abort();
        return std::move(*result);
    }

    TrustAssessment Assess(const ExtensionMetadata& observed)
    {
        auto copy = observed.Clone();
        if (!copy) std::abort();
        return TrustAssessment::Evaluate(std::move(*copy), {&observed, observed.DeclaredSha256()}, Trust);
    }

    DependencyPlan Plan(const ExtensionMetadata& observed)
    {
        const std::array assessments{Assess(observed)};
        auto result = DependencyPlan::Resolve(assessments);
        if (!result) std::abort();
        return std::move(*result);
    }

    template<typename T>
    bool ErrorIs(const std::expected<T, SNativeLoadFailure>& result, ENativeLoadReason reason,
                 bool attempted = false)
    {
        if (!result && result.error().Reason == reason &&
            result.error().NativeCodeMayHaveRun() == attempted)
            return true;
        if (!result)
            std::cerr << "Unexpected failure: phase " << static_cast<int>(result.error().Phase)
                      << ", reason " << static_cast<int>(result.error().Reason)
                      << ", domain " << static_cast<int>(result.error().Domain)
                      << ", code " << result.error().NativeCode << ", "
                      << result.error().Diagnostic.data() << '\n';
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
        if (!preparation) return ErrorIs(preparation, InvalidCandidate);
        if (!ErrorIs(loader.LoadNext(std::move(*preparation), observed, {}, Environment), TrustRefused))
            return false;
        preparation = loader.PrepareNext(good, Environment);
        if (!preparation || !ErrorIs(loader.LoadNext(std::move(*preparation), observed, Trust, {}),
                                     EnvironmentRefused))
            return false;
        preparation = loader.PrepareNext(good, Environment);
        if (!preparation || !ErrorIs(loader.LoadNext(std::move(*preparation), wrong, Trust, Environment),
                                     TrustRefused))
            return false;
        preparation = loader.PrepareNext(good, Environment);
        if (!preparation || !ErrorIs(mismatch.LoadNext(std::move(*preparation), wrong, Trust, Environment),
                                     CandidateMismatch))
            return false;
        return MarkerSize(marker) == 0 && loader.LoadedCount() == 0;
    }

    [[maybe_unused]] bool TestLoad(const std::filesystem::path& good, std::string_view digest,
                  const std::filesystem::path& marker)
    {
        const std::array required{SDependencyDeclaration{"demo.base", EDependencyKind::Required,
            {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
        auto base = Metadata("demo.base", digest);
        auto dependent = Metadata("demo.dependent", digest, required);
        const std::array assessments{Assess(dependent), Assess(base)};
        auto plan = DependencyPlan::Resolve(assessments);
        if (!plan) return false;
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
        HANDLE write = ::CreateFileW(copy.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE |
                                     FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (write != INVALID_HANDLE_VALUE)
        {
            ::CloseHandle(write);
            return false;
        }
        if (::GetLastError() != ERROR_SHARING_VIOLATION) return false;
#else
        { std::ofstream corrupt{copy, std::ios::binary | std::ios::trunc}; corrupt << "replacement"; }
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
        if (!second) return false;
        auto next = loader.LoadNext(std::move(*second), dependent, Trust, Environment);
        if (!next || loader.LoadedCount() != 2 || loader.NextCandidate() ||
            !ErrorIs(loader.PrepareNext(good, Environment), NoNextCandidate))
            return false;
        return MarkerSize(marker) == 2;
    }

    [[maybe_unused]] bool TestPostLoadFailure(const std::filesystem::path& path, std::string_view digest,
                             ENativeLoadReason reason, const std::filesystem::path& marker)
    {
        auto observed = Metadata("demo.failure", digest);
        NativeLoader loader{Plan(observed)};
        auto prepared = loader.PrepareNext(path, Environment);
        if (!prepared) return false;
        const auto before = MarkerSize(marker);
        const auto result = loader.LoadNext(std::move(*prepared), observed, Trust, Environment);
        return ErrorIs(result, reason, true) && MarkerSize(marker) == before + 1 &&
               loader.LoadedCount() == 0 &&
               ErrorIs(loader.PrepareNext(path, Environment), SessionFailed);
    }

#if defined(UE_NATIVE_LOADER_BENCHMARK)
    bool Benchmark(const std::filesystem::path& path, std::string_view digest)
    {
        using Clock = std::chrono::steady_clock;
        std::array<double, 7> preparation{}, loading{};
        auto observed = Metadata("demo.benchmark", digest);
        for (std::size_t i = 0; i < preparation.size(); ++i)
        {
            NativeLoader loader{Plan(observed)};
            // Distinct fixture paths prevent Windows loader cache reuse.
            const auto copy = path.parent_path() /
                ("ue-loader-bench-" + std::to_string(i) + path.extension().string());
            std::filesystem::copy_file(path, copy, std::filesystem::copy_options::overwrite_existing);
            const auto start = Clock::now();
            auto prepared = loader.PrepareNext(copy, Environment);
            const auto middle = Clock::now();
            if (!prepared) return false;
            auto loaded = loader.LoadNext(std::move(*prepared), observed, Trust, Environment);
            const auto end = Clock::now();
            if (!loaded || !loaded->Descriptor()) return false;
            preparation[i] = std::chrono::duration<double, std::micro>(middle - start).count();
            loading[i] = std::chrono::duration<double, std::micro>(end - middle).count();
        }
        std::ranges::sort(preparation);
        std::ranges::sort(loading);
        std::cout << "Native preparation min/median/max (us): " << preparation.front() << '/'
                  << preparation[3] << '/' << preparation.back() << '\\n';
        std::cout << "Native load and ABI min/median/max (us): " << loading.front() << '/'
                  << loading[3] << '/' << loading.back() << '\\n';
        return true;
    }
#endif
}

int main(int argc, char** argv)
{
    if (argc != 8) return EXIT_FAILURE;
    try
    {
        const std::filesystem::path good{argv[1]}, missing{argv[3]}, malformed{argv[5]}, marker{argv[7]};
#if defined(UE_NATIVE_LOADER_BENCHMARK)
        if (!Benchmark(good, argv[2])) return EXIT_FAILURE;
#else
        if (!TestRefusals(good, argv[2], marker) ||
            !TestLoad(good, argv[2], marker) ||
            !TestPostLoadFailure(missing, argv[4], MissingSymbol, marker) ||
            !TestPostLoadFailure(malformed, argv[6], AbiFailure, marker))
            return EXIT_FAILURE;
#endif
        std::cout << "Native extension loading: OK\\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\\n';
        return EXIT_FAILURE;
    }
}
