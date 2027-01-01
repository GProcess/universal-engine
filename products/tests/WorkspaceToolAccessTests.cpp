#include "../development/src/WorkspaceToolAccess.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <random>
#include <stdexcept>
#include <utility>

namespace
{
    namespace fs = std::filesystem;
    using namespace ue::development;
    using detail::WorkspaceToolAccess;

    struct SFixture
    {
        fs::path Root;
        WorkspaceRoots Roots;

        SFixture()
        {
            const auto temp = fs::canonical(fs::temp_directory_path());
            std::random_device random;
            for (unsigned attempt = 0; attempt < 32; ++attempt)
            {
                const auto candidate = temp / ("ue-tool-workspace-" + std::to_string(random()) +
                                               "-" + std::to_string(random()));
                if (fs::create_directory(candidate))
                {
                    Root = candidate;
                    break;
                }
            }
            if (Root.empty())
                throw std::runtime_error("Cannot create workspace fixture");
            try
            {
                Roots = {Root / "source", Root / "work", Root / "output"};
                for (const auto& path : Roots)
                {
                    fs::create_directory(path);
                    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace);
                }
                fs::create_directory(Roots[1] / "nested");
                fs::create_directory(Root / "outside");
            }
            catch (...)
            {
                std::error_code error;
                fs::remove_all(Root, error);
                throw;
            }
        }

        ~SFixture()
        {
            std::error_code error;
            fs::remove_all(Root, error);
        }
    };

    struct SPolicy
    {
        bool Stable = true;
        unsigned Calls = 0;
        unsigned RefuseAt = 0;
    };

    bool Environment(void* context, std::uint64_t incarnation, const WorkspaceRoots&) noexcept
    {
        auto& policy = *static_cast<SPolicy*>(context);
        ++policy.Calls;
        return policy.Stable && incarnation != 0 &&
               (policy.RefuseAt == 0 || policy.Calls < policy.RefuseAt);
    }

    bool Authorize(void*, const SWorkspaceRequest&) noexcept
    {
        return false;
    }

    bool Check(bool value, const char* message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }
} // namespace

int main()
{
    try
    {
        SFixture fixture;
        SPolicy policy;
        auto project = ParseProject(
            R"({"schema":1,"id":"fixture.tool","version":"1.0.0","inputs":[],"outputs":[]})");
        if (!project)
            return EXIT_FAILURE;
        auto opened = Workspace::Open(std::move(*project), fixture.Roots,
                                      {&policy, Environment, Authorize});
        if (!opened)
            return EXIT_FAILURE;
        auto workspace = std::move(*opened);
        const auto id = workspace.Incarnation();
        const auto verify = [&](const fs::path& path)
        { return WorkspaceToolAccess::Verify(workspace, id, path); };
        bool ok = Check(verify(fixture.Roots[0]).has_value(), "admitted source root");
        ok &= Check(verify(fixture.Roots[1] / "nested").has_value(), "nested working directory");
        ok &= Check(verify(fixture.Roots[2]).has_value(), "admitted output root");
        ok &= Check(!verify(fixture.Root / "outside"), "outside root refused");
        ok &= Check(!verify(fixture.Roots[1] / "nested" / ".."), "alias refused");
        ok &= Check(!verify("relative"), "relative directory refused");
        ok &= Check(!verify(fixture.Roots[1] / "missing"), "missing directory refused");
        ok &= Check(!WorkspaceToolAccess::Verify(*opened, id, fixture.Roots[1]),
                    "moved workspace refused");
        ok &= Check(!WorkspaceToolAccess::Verify(workspace, id + 1, fixture.Roots[1]),
                    "wrong incarnation refused");
        policy.Stable = false;
        ok &= Check(!verify(fixture.Roots[1]), "revoked environment refused");
        policy.Stable = true;
        policy.Calls = 0;
        policy.RefuseAt = 2;
        ok &= Check(!verify(fixture.Roots[1]) && policy.Calls == 2,
                    "environment rechecked after native observation");
        policy.RefuseAt = 0;
#if defined(__linux__)
        fs::create_directory_symlink(fixture.Root / "outside", fixture.Roots[1] / "link");
        ok &= Check(!verify(fixture.Roots[1] / "link"), "redirected directory refused");
        fs::rename(fixture.Roots[0], fixture.Root / "old-source");
        fs::create_directory(fixture.Roots[0]);
        ok &= Check(!verify(fixture.Roots[1]), "changed independent root refused");
#endif
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Workspace tool fixture error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
