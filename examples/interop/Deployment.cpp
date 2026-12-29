#include "Applications.hpp"

#include <ue/extension/ExtensionLoading.hpp>

#ifdef UE_INSTALLED_APPLICATIONS
#include <ApplicationPins.hpp>
#ifdef _WIN32
#include <windows.h>
#endif
#endif

#include <fstream>
#include <stdexcept>

namespace sample
{
    namespace
    {
        namespace proc = ue::process;
        using Route = host::EBoundedRoute;
        using ue::TResult;

        constexpr io::SExchange Validator(std::size_t domain, std::string_view id)
        {
            return {{id, Version, "sample.validator", id, Version}, Bytes(domain), Bytes(domain)};
        }

        constexpr io::SExpectedValue Text(std::size_t domain)
        {
            return {Domains[domain], Version, io::ERepresentation::Utf8, Version};
        }

        constexpr io::SExchange Parser(std::size_t domain, std::string_view id)
        {
            return {{id, Version, "sample.parser", id, Version}, Text(domain), Group.Input};
        }

        constexpr io::SAdapterDefinition Adapter(std::size_t domain)
        {
            return {{"sample.utf8", Version, Bytes(domain), Text(domain)},
                    io::EAdapterOperation::BytesToUtf8,
                    {ue::information::EConversionPreservation::Lossless,
                     ue::information::EConversionReversibility::Reversible}};
        }

        constexpr std::array Validators{Validator(0, "sample.validate_ms"),
                                        Validator(1, "sample.validate_logs")};
        constexpr std::array Parsers{Parser(0, "sample.read_ms"), Parser(1, "sample.count_events")};
        constexpr std::array Adapters{Adapter(0), Adapter(1)};

        bool Matches(const host::SBoundedNode& node, Route route,
                     const io::SExchange& expected) noexcept
        {
            if (!node.Offer || node.Offer->Route != route || node.Adapter ||
                !node.Definition.empty())
            {
                return false;
            }
            const auto& offer = node.Offer->Offer;
            return offer.Contribution.Text() == expected.Identity.Id &&
                   offer.Contract.Text() == expected.Identity.Contract &&
                   io::detail::EqualVersion(offer.ContributionVersion, Version) &&
                   io::detail::EqualVersion(offer.ContractVersion, Version);
        }

        // The schema 2 parser has already verified every immediate edge. Never
        // approve a prefix, even with a known plan ID. It could publish raw logs.
        bool ApprovedPlan(const host::SBoundedPlan& plan, void*) noexcept
        {
            if (!io::detail::EqualVersion(plan.Version, Version) || plan.Entry != "run" ||
                plan.Definitions.size() != 1 || plan.Definitions.front().Name != "run" ||
                plan.Sites.size() != 4)
            {
                return false;
            }
            const auto& nodes = plan.Definitions.front().Nodes;
            constexpr std::array names{"validate", "text", "parse", "group"};
            if (nodes.size() != names.size())
            {
                return false;
            }
            for (std::size_t i = 0; i < names.size(); ++i)
            {
                if (nodes[i].Name != names[i] || plan.Sites[i].Definition != 0 ||
                    plan.Sites[i].Node != i)
                {
                    return false;
                }
            }
            if (!nodes[1].Adapter || nodes[1].Offer || !nodes[1].Definition.empty())
            {
                return false;
            }
            const auto adapter = nodes[1].Adapter->View();
            for (std::size_t i = 0; i < Domains.size(); ++i)
            {
                if (plan.Id.Text() == Domains[i])
                {
                    return Matches(nodes[0], Route::Native, Validators[i]) &&
                           adapter.Id == Adapters[i].Selection.Id &&
                           io::detail::EqualVersion(adapter.Version, Version) &&
                           io::detail::SameAssociation(adapter.Source, Bytes(i)) &&
                           io::detail::SameAssociation(adapter.Target, Text(i)) &&
                           Matches(nodes[2], Route::External, Parsers[i]) &&
                           Matches(nodes[3], Route::Wasm, Group);
                }
            }
            return false;
        }

        bool Process(const proc::SProcessSpecification& spec, proc::EProcessAdmissionPhase,
                     void* context) noexcept
        {
            const auto& expected = *static_cast<const proc::SProcessSpecification*>(context);
            return spec.Executable == expected.Executable &&
                   spec.WorkingDirectory == expected.WorkingDirectory &&
                   spec.Arguments == expected.Arguments && spec.Environment.empty();
        }

        bool Transfer(const proc::SProcessSpecification& spec,
                      const ue::boundary::LocalEndpoint& endpoint, void* context) noexcept
        {
            return endpoint.HasValue() &&
                   Process(spec, proc::EProcessAdmissionPhase::EndpointTransfer, context);
        }

        bool Guest(const io::SWasmDeployment& candidate, const io::SExchange& offer,
                   const proc::ExternalProcess* child, void* context) noexcept
        {
            const auto& expected = *static_cast<const io::SWasmDeployment*>(context);
            return &offer == &Group && (!child || child->Id()) &&
                   candidate.Worker == expected.Worker &&
                   candidate.Directory == expected.Directory &&
                   candidate.WorkerDigest == expected.WorkerDigest &&
                   candidate.ModuleDigest == expected.ModuleDigest;
        }

        using Lease = std::shared_ptr<unsigned>;

        TResult<io::SNativeExchangeSource> Acquire(void* context) noexcept
        {
            auto& pin = *static_cast<Lease*>(context);
            if (pin)
            {
                return io::detail::Invalid();
            }
            try
            {
                pin = std::make_shared<unsigned>(0);
                return io::SNativeExchangeSource{pin, &ue_extension_bounded_query,
                                                 &ue_extension_bounded_describe,
                                                 &ue_extension_bounded_invoke};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        TResult<void> Release(void* context) noexcept
        {
            auto& pin = *static_cast<Lease*>(context);
            if (!pin || pin.use_count() != 1)
            {
                return io::detail::Invalid();
            }
            pin.reset();
            return {};
        }

        bool Native(const io::SNativeExchangeSource& source, const io::SExchange* offer,
                    void* context) noexcept
        {
            return source.Instance.get() == static_cast<Lease*>(context)->get() &&
                   (!offer || offer == &Validators[0] || offer == &Validators[1]);
        }

        bool External(const proc::ExternalProcess& child,
                      const ue::information::ExtensionId& origin, const io::SExchange* offer,
                      void*) noexcept
        {
            return child.Id() && origin.Text() == "sample.parser" &&
                   (!offer || offer == &Parsers[0] || offer == &Parsers[1]);
        }

        bool Command(bool composition, void*) noexcept
        {
            return composition;
        }

        bool Offer(const host::SBoundedMember& member, const io::SExchange& offer, void*) noexcept
        {
            return std::ranges::any_of(member.Offers,
                                       [&](const auto& entry) { return &entry == &offer; });
        }

        bool Conversion(const io::SAdapterDefinition& adapter, void*) noexcept
        {
            return &adapter == &Adapters[0] || &adapter == &Adapters[1];
        }

#ifdef UE_INSTALLED_APPLICATIONS
        std::filesystem::path Companions()
        {
#ifdef _WIN32
            std::wstring name(32768, L'\0');
            const auto used =
                GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
            if (!used || used >= name.size())
                throw std::runtime_error("Application image unavailable");
            name.resize(used);
            const std::filesystem::path image{name};
#elif defined(__linux__)
            const auto image = std::filesystem::read_symlink("/proc/self/exe");
#else
            const std::filesystem::path image;
#endif
            if (!image.is_absolute() || !std::filesystem::is_regular_file(image))
                throw std::runtime_error("Invalid application image");
            const auto directory = std::filesystem::canonical(image).parent_path() / "applications";
            if (!std::filesystem::is_directory(std::filesystem::symlink_status(directory)) ||
                std::filesystem::canonical(directory) != directory)
                throw std::runtime_error("Invalid application directory");
            return directory;
        }
#endif

        void Verify(const std::filesystem::path& file, std::string_view expected)
        {
            if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(file)) ||
                std::filesystem::hard_link_count(file) != 1)
                throw std::runtime_error("Invalid application file");
            const auto size = std::filesystem::file_size(file);
            if (!size || size > ue::extension::MaxNativeArtifactBytes)
            {
                throw std::runtime_error("Invalid application artifact size");
            }
            ue::extension::LoaderBytes bytes(static_cast<std::size_t>(size));
            std::ifstream input(file, std::ios::binary);
            if (!input.read(reinterpret_cast<char*>(bytes.data()),
                            static_cast<std::streamsize>(size)) ||
                input.peek() != std::char_traits<char>::eof() || input.bad())
            {
                throw std::runtime_error("Application artifact read failed");
            }
            const auto hash = ue::extension::detail::HashLoaderArtifact(bytes);
            if (!hash || std::string_view{hash->data(), hash->size()} != expected)
            {
                throw std::runtime_error("Application artifact mismatch");
            }
        }
    } // namespace

    Deployment::Deployment()
        : Native_{&Acquire, &Release, {&Native, &Instance_}, &Instance_},
          External_{&Parser_,
                    ue::information::ExtensionId::Parse("sample.parser").value(),
                    {&Process, &Process, &Process, &Parser_},
                    {&Transfer, &Parser_},
                    {&External, nullptr}},
          Wasm_{&Guest_,
                {&Guest, &Guest_},
                {&Process, &Process, &Process, &Worker_},
                {&Transfer, &Worker_}},
          Members_{
              host::SBoundedMember{Route::Native, "sample.native", Validators, &Native_},
              host::SBoundedMember{Route::External, "sample.parser", Parsers, nullptr, &External_},
              host::SBoundedMember{Route::Wasm, "ue.wasm", {&Group, 1}, nullptr, nullptr, &Wasm_}}
    {
        // Approval and protection of the whole prefix and its dependencies
        // through cleanup are prerequisites. Hashes establish consistency only.
#ifdef UE_INSTALLED_APPLICATIONS
        const auto stage = Companions();
        constexpr std::string_view digests{UE_APPLICATION_DIGESTS};
#else
        const std::filesystem::path stage{UE_APPLICATION_STAGE};
        std::array<char, 192> pins{};
        std::ifstream input(stage / "pins", std::ios::binary);
        if (!stage.is_absolute() || !input.read(pins.data(), 192) ||
            input.peek() != std::char_traits<char>::eof() || input.bad())
        {
            throw std::runtime_error("Missing deployment evidence");
        }
        const std::string_view digests{pins.data(), pins.size()};
#endif
        if (digests.size() != 192 || !ue::extension::IsSha256Hex(digests.substr(128)))
        {
            throw std::runtime_error("Invalid module identity");
        }
        Parser_ = {stage / ("parser" UE_APPLICATION_SUFFIX), stage, {}, {}};
        Guest_ = {stage / ("worker" UE_APPLICATION_SUFFIX), stage,
                  std::string{digests.substr(64, 64)}, std::string{digests.substr(128)}};
        Worker_ = {Guest_.Worker, stage, {Guest_.ModuleDigest}, {}};
        Verify(Parser_.Executable, digests.substr(0, 64));
        Verify(Guest_.Worker, Guest_.WorkerDigest);
    }

    host::SBoundedProfile Deployment::Profile() const& noexcept
    {
        return {"sample.applications",
                Members_,
                Adapters,
                {&Command, &ApprovedPlan, &Offer, &Conversion, nullptr}};
    }
} // namespace sample
