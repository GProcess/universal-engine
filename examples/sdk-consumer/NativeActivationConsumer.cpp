#include <ue/extension/Activation.hpp>

#include <cstdlib>
#include <iostream>
#include <type_traits>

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

    bool Environment(ENativeEnvironmentStage, const ExtensionMetadata&, const std::filesystem::path&,
                     void*) noexcept
    {
        return true;
    }

    bool Authorize(const ExtensionMetadata&, void*) noexcept
    {
        return true;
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
        auto loaded = coordinator.LoadNext(std::move(*prepared), metadata, Trust, NativeEnvironment);
        if (!loaded)
            std::abort();
        return *loaded;
    }

    bool ErrorIs(const std::expected<void, SActivationFailure>& result, EActivationReason reason,
                 bool attempted = false,
                 EActivationCleanup cleanup = EActivationCleanup::NotRequired)
    {
        return !result && result.error().Reason == reason && result.error().Attempted == attempted &&
               result.error().Cleanup == cleanup;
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
        state.Refused =
            ErrorIs(state.Coordinator.Activate(state.Index, Evidence(state.Metadata), Trust, Policy),
                    Busy);
        return state.Refused;
    }

    bool Success(const std::filesystem::path& path, std::string_view digest)
    {
        const std::array dependencies{
            SDependencyDeclaration{"demo.base", EDependencyKind::Required,
                                   {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
        auto base = Metadata("demo.base", digest);
        auto dependent = Metadata("demo.dependent", digest, dependencies);
        const std::array assessments{Assess(dependent), Assess(base)};
        ActivationCoordinator coordinator{Resolve(assessments)};
        if (coordinator.State(0) ||
            !ErrorIs(coordinator.Activate(0, Evidence(base), Trust, Policy), NotLoaded))
            return false;
        const auto first = Load(coordinator, path, base);
        const auto second = Load(coordinator, path, dependent);
        if (coordinator.State(first) != Loaded || coordinator.State(second) != Loaded ||
            !ErrorIs(coordinator.Activate(second, Evidence(dependent), Trust, Policy),
                     DependencyInactive) ||
            !ErrorIs(coordinator.Activate(first, Evidence(base), {}, Policy), TrustRefused) ||
            !ErrorIs(coordinator.Activate(first, Evidence(dependent), Trust, Policy),
                     TrustRefused) ||
            !ErrorIs(coordinator.Activate(first, Evidence(base), Trust, {}), AuthorityRefused) ||
            coordinator.State(first) != Loaded)
            return false;
        SReentrant reentrant{coordinator, base, first};
        if (!coordinator.Activate(first, Evidence(base), Trust, {&Reentrant, &reentrant}) ||
            !reentrant.Refused || coordinator.State(first) != Active ||
            !ErrorIs(coordinator.Activate(first, Evidence(base), Trust, Policy), InvalidState) ||
            !coordinator.Activate(second, Evidence(dependent), Trust, Policy))
            return false;
        return coordinator.State(second) == Active;
    }

    bool Failure(const std::filesystem::path& path, std::string_view digest, EActivationReason reason,
                 EActivationCleanup cleanup)
    {
        auto metadata = Metadata("demo.failure", digest);
        const std::array assessments{Assess(metadata)};
        ActivationCoordinator coordinator{Resolve(assessments)};
        const auto index = Load(coordinator, path, metadata);
        return ErrorIs(coordinator.Activate(index, Evidence(metadata), Trust, Policy), reason, true,
                       cleanup) &&
               coordinator.State(index) == ActivationFailed &&
               ErrorIs(coordinator.Activate(index, Evidence(metadata), Trust, Policy), InvalidState);
    }
} // namespace

int main(int argc, char** argv)
{
    if (argc != 11)
        return 1;
    using enum EActivationCleanup;
    const bool success =
        Success(argv[1], argv[2]) &&
        Failure(argv[3], argv[4], InterfaceUnavailable, Unconfirmed) &&
        Failure(argv[5], argv[6], InvalidInterface, Unconfirmed) &&
        Failure(argv[7], argv[8], InitializationFailed, Confirmed) &&
        Failure(argv[9], argv[10], InitializationFailed, Unconfirmed);
    std::cout << "Native activation: " << (success ? "OK" : "FAILED") << '\n';
    return success ? 0 : 1;
}
