#pragma once

#include "../../app/host/BoundedSelection.hpp"

namespace sample
{
    namespace io = ue::interop;
    namespace host = ue::host;
    inline constexpr ue::SVersion Version{1, 0, 0};
    inline constexpr std::array<std::string_view, 2> Domains{"sample.measurements", "sample.logs"};

    constexpr io::SExpectedValue Bytes(std::size_t domain) noexcept
    {
        return {Domains[domain], Version, io::ERepresentation::Bytes, Version};
    }

    inline constexpr io::SExchange Group{
        {"sample.group", Version, "sample.wasm", "sample.grouping", Version},
        {"sample.addends", Version, io::ERepresentation::KeyedUInt64, Version},
        {"sample.grouped", Version, io::ERepresentation::KeyedUInt64, Version}};

    // The deployment owns all policy and process state referenced by Profile().
    class Deployment final
    {
    public:
        Deployment();
        Deployment(const Deployment&) = delete;
        Deployment& operator=(const Deployment&) = delete;
        [[nodiscard]] host::SBoundedProfile Profile() const& noexcept;
        host::SBoundedProfile Profile() const&& = delete;

    private:
#ifdef UE_INSTALLED_APPLICATIONS
        [[nodiscard]] static std::string_view InstalledDigests() noexcept;
#endif
        std::shared_ptr<unsigned> Instance_;
        ue::process::SProcessSpecification Parser_;
        io::SWasmDeployment Guest_;
        ue::process::SProcessSpecification Worker_;
        host::SBoundedNative Native_;
        host::SBoundedExternal External_;
        host::SBoundedWasm Wasm_;
        std::array<host::SBoundedMember, 3> Members_;
    };
} // namespace sample
