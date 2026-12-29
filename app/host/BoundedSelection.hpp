#pragma once

#include "BoundedPlan.hpp"
#include "Invocation.hpp"

#include "../../src/interop/NativeExchange.hpp"
#include "../../src/interop/WasmExchange.hpp"

namespace ue::host
{
    // Private trusted deployment inputs. Acquire must either return an exact
    // pin of the active instance and module or leave no acquired resource.
    // Release is called once after the session relinquishes its pin.
    struct SBoundedNative
    {
        TResult<interop::SNativeExchangeSource> (*Acquire)(void*) noexcept = nullptr;
        TResult<void> (*Release)(void*) noexcept = nullptr;
        interop::SNativeExchangePolicy Policy;
        void* Context = nullptr;
    };

    struct SBoundedExternal
    {
        const process::SProcessSpecification* Specification = nullptr;
        information::ExtensionId Origin;
        process::SProcessPolicy Process;
        process::SEndpointTransferPolicy Transfer;
        interop::SExchangePolicy Policy;
    };

    struct SBoundedWasm
    {
        const interop::SWasmDeployment* Deployment = nullptr;
        interop::SWasmAuthority Authority;
        process::SProcessPolicy Process;
        process::SEndpointTransferPolicy Transfer;
    };

    struct SBoundedMember
    {
        EBoundedRoute Route;
        std::string_view Origin;
        std::span<const interop::SExchange> Offers;
        const SBoundedNative* Native = nullptr;
        const SBoundedExternal* External = nullptr;
        const SBoundedWasm* Wasm = nullptr;
    };

    struct SBoundedAuthority
    {
        bool (*Command)(bool composition, void*) noexcept = nullptr;
        bool (*Plan)(const SBoundedPlan&, void*) noexcept = nullptr;
        bool (*Offer)(const SBoundedMember&, const interop::SExchange&, void*) noexcept = nullptr;
        bool (*Adapter)(const interop::SAdapterDefinition&, void*) noexcept = nullptr;
        void* Context = nullptr;
    };

    // The operator cannot construct or modify this inventory. Keep all
    // member, catalogue, association and policy storage stable until cleanup.
    struct SBoundedProfile
    {
        std::string_view Id;
        std::span<const SBoundedMember> Members;
        std::span<const interop::SAdapterDefinition> Adapters;
        SBoundedAuthority Authority;
    };

    struct SBoundedLeaf
    {
        const SBoundedMember* Member = nullptr;
        const interop::SExchange* Offer = nullptr;
        const interop::SAdapterDefinition* Adapter = nullptr;

        [[nodiscard]] interop::SExpectedValue Input() const noexcept
        {
            return Offer ? Offer->Input : Adapter->Selection.Source;
        }

        [[nodiscard]] interop::SExpectedValue Output() const noexcept
        {
            return Offer ? Offer->Output : Adapter->Selection.Target;
        }
    };

    // A selected plan borrows only the immutable deployment. Distinct member
    // slots are in first-use order and are closed in reverse order.
    struct SBoundedSelection
    {
        std::array<SBoundedLeaf, MaximumBoundedOperations> Leaves{};
        std::array<const SBoundedMember*, MaximumBoundedOperations> Members{};
        std::size_t Count = 0;
        std::size_t MemberCount = 0;
        BoundedTraffic Budget;

        [[nodiscard]] std::span<const SBoundedLeaf> Steps() const& noexcept
        {
            return std::span{Leaves}.first(Count);
        }
        std::span<const SBoundedLeaf> Steps() const&& = delete;

        [[nodiscard]] std::span<const SBoundedMember* const> Required() const& noexcept
        {
            return std::span{Members}.first(MemberCount);
        }
        std::span<const SBoundedMember* const> Required() const&& = delete;
    };

    [[nodiscard]] std::string_view RouteName(EBoundedRoute route) noexcept;

    // Pure passive validation. No callback, lease acquisition or code entry.
    [[nodiscard]] bool FitsBoundedInventory(std::span<const SBoundedProfile> profiles,
                                            std::size_t limit) noexcept;

    [[nodiscard]] std::expected<SBoundedSelection, ECode>
    SelectBoundedInvocation(const SBoundedProfile& profile, const SBoundedRequest& request,
                            std::size_t limit, const SDeadline* deadline = nullptr) noexcept;

    [[nodiscard]] std::expected<SBoundedSelection, ECode>
    SelectBoundedPlan(const SBoundedProfile& profile, const SBoundedPlan& plan, std::size_t limit,
                      const SDeadline* deadline = nullptr) noexcept;
} // namespace ue::host
