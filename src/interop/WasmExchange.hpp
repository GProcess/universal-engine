#pragma once

#include "ExternalExchange.hpp"

#include <ue/extension/Metadata.hpp>

namespace ue::interop
{
    // Private trial. The trusted owner must verify the worker and embedded guest
    // together, protect the deployment against replacement and keep the policy
    // context and selected exchange alive until close. Digests alone grant nothing.
    struct SWasmDeployment
    {
        std::filesystem::path Worker;
        std::filesystem::path Directory;
        std::string WorkerDigest;
        std::string ModuleDigest;
    };

    struct SWasmAuthority
    {
        bool (*Approve)(const SWasmDeployment&, const SExchange&, const process::ExternalProcess*,
                        void*) noexcept = nullptr;
        void* Context = nullptr;
    };

    class WasmExchange final
    {
        using Control = process::SInteractionControl;
        using Failure = process::SSessionOpenFailure;

    public:
        [[nodiscard]] static std::expected<std::unique_ptr<WasmExchange>, Failure>
        Open(const SWasmDeployment& deployment, const SExchange& selected, SWasmAuthority authority,
             process::SProcessPolicy launch, process::SEndpointTransferPolicy transfer,
             Control control)
        {
            const auto fail = [](std::error_code e)
            { return std::unexpected(Failure{process::ESessionOpenPhase::Preparation, e}); };
            if (!extension::IsSha256Hex(deployment.WorkerDigest) ||
                !extension::IsSha256Hex(deployment.ModuleDigest) || !authority.Approve ||
                !authority.Approve(deployment, selected, nullptr, authority.Context))
                return fail(std::make_error_code(std::errc::permission_denied));
            try
            {
                std::unique_ptr<WasmExchange> owner{
                    new WasmExchange{deployment, selected, authority}};
                auto prepared = process::PreparedProcess::Prepare(
                    {deployment.Worker, deployment.Directory, {deployment.ModuleDigest}, {}},
                    launch);
                if (!prepared)
                    return fail(prepared.error());
                auto origin = information::ExtensionId::Parse("ue.wasm");
                if (!origin)
                    return fail(std::make_error_code(std::errc::invalid_argument));
                auto opened = ExternalExchange::Open(std::move(*prepared), std::move(*origin),
                                                     std::span{&selected, 1}, launch, transfer,
                                                     {&Check, owner.get()}, control);
                if (!opened)
                    return std::unexpected(opened.error());
                owner->Session_ = std::move(*opened);
                return owner;
            }
            catch (const std::bad_alloc&)
            {
                return fail(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        [[nodiscard]] bool Supports(const SExchange& selected) const noexcept
        {
            return &selected == &Selected_ && Session_->Supports(selected);
        }

        [[nodiscard]] std::expected<std::size_t, SExchangeError>
        Invoke(std::span<const std::byte> input, std::span<std::byte> output, Control control)
        {
            if (detail::Overlaps(std::as_bytes(std::span{this, 1}), output) ||
                detail::Overlaps(detail::Bytes(Deployment_.WorkerDigest), output) ||
                detail::Overlaps(detail::Bytes(Deployment_.ModuleDigest), output))
                return std::unexpected(
                    SExchangeError{std::make_error_code(std::errc::invalid_argument)});
            return Session_->Invoke(Selected_, input, output, {&Check, this}, control);
        }

        [[nodiscard]] TResult<void> Close() noexcept
        {
            return Session_->Close();
        }
        [[nodiscard]] bool Active() const noexcept
        {
            return Session_->IsActive();
        }
        WasmExchange(const WasmExchange&) = delete;
        WasmExchange& operator=(const WasmExchange&) = delete;

    private:
        WasmExchange(const SWasmDeployment& deployment, const SExchange& selected,
                     SWasmAuthority authority)
            : Deployment_(deployment), Selected_(selected), Authority_(authority)
        {
        }
        static bool Check(const process::ExternalProcess& child,
                          const information::ExtensionId& origin, const SExchange* selected,
                          void* context) noexcept
        {
            auto& owner = *static_cast<WasmExchange*>(context);
            return child.Id() && origin.Text() == "ue.wasm" &&
                   (!selected || selected == &owner.Selected_) &&
                   owner.Authority_.Approve(owner.Deployment_, owner.Selected_, &child,
                                            owner.Authority_.Context);
        }
        SWasmDeployment Deployment_;
        const SExchange& Selected_;
        SWasmAuthority Authority_;
        std::unique_ptr<ExternalExchange> Session_;
    };
} // namespace ue::interop
