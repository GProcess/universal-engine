#include <ue/development/Workspace.hpp>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#if defined(__linux__)
#include <sys/stat.h>
#endif

namespace
{
    namespace fs = std::filesystem;
    using namespace ue::development;

    bool Check(bool value, std::string_view message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }

    class Fixture final
    {
    public:
        Fixture()
        {
            const auto temp = fs::canonical(fs::temp_directory_path());
            std::random_device random;
            for (unsigned attempt = 0; attempt < 32; ++attempt)
            {
                auto path = temp / ("ue-workspace-" + std::to_string(random()) + "-" +
                                    std::to_string(random()));
                if (fs::create_directory(path))
                {
                    Root = std::move(path);
                    break;
                }
            }
            if (Root.empty())
                throw std::runtime_error("Cannot create isolated fixture");
            try
            {
                Roots = {Root / "source", Root / "work", Root / "output"};
                for (const auto& path : Roots)
                {
                    fs::create_directory(path);
                    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace);
                }
                fs::permissions(Root, fs::perms::owner_all, fs::perm_options::replace);
                fs::create_directory(Root / "outside");
                std::ofstream(Root / "outside" / "marker.txt", std::ios::binary) << "outside";
                std::ofstream(Roots[0] / "input.txt", std::ios::binary) << "abc";
                std::ofstream(Roots[0] / "empty.txt", std::ios::binary);
                fs::create_directory(Roots[1] / "nested");
            }
            catch (...)
            {
                std::error_code error;
                fs::remove_all(Root, error);
                throw;
            }
        }

        Fixture(const Fixture&) = delete;
        Fixture& operator=(const Fixture&) = delete;

        ~Fixture()
        {
            std::error_code error;
            fs::remove_all(Root, error);
            if (error)
                std::cerr << "Fixture cleanup failed: " << error.message() << '\n';
        }

        fs::path Root;
        WorkspaceRoots Roots;
    };

    struct SPolicy
    {
        bool Stable = true;
        bool Permit = true;
        std::uint64_t ExpectedIncarnation = 0;
        unsigned Requests = 0;
        unsigned RefuseAt = 0;
        std::size_t MaximumBudget = 131072;
    };

    bool Environment(void* context, std::uint64_t id, const WorkspaceRoots&) noexcept
    {
        const auto& policy = *static_cast<SPolicy*>(context);
        return policy.Stable && id != 0 &&
               (policy.ExpectedIncarnation == 0 || policy.ExpectedIncarnation == id);
    }

    bool Authorize(void* context, const SWorkspaceRequest& request) noexcept
    {
        auto& policy = *static_cast<SPolicy*>(context);
        ++policy.Requests;
        return policy.Permit && request.Incarnation == policy.ExpectedIncarnation &&
               request.ByteBudget <= policy.MaximumBudget &&
               (policy.RefuseAt == 0 || policy.Requests < policy.RefuseAt);
    }

    ue::TResult<ProjectDefinition> Project()
    {
        return ParseProject(
            R"({"schema":1,"id":"fixture.workspace","version":"1.0.0","inputs":["input.txt","empty.txt","link.txt","hard.txt","fifo.txt","linked/marker.txt"],"outputs":["result.bin","partial.bin","empty.bin"]})");
    }

    ProjectRelativePath Path(std::string_view text)
    {
        auto path = ProjectRelativePath::Parse(text);
        if (!path)
            throw std::runtime_error("Invalid fixture path");
        return std::move(*path);
    }

    bool Unchanged(const fs::path& path, std::string_view expected)
    {
        std::ifstream input(path, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>{input},
                               std::istreambuf_iterator<char>{}};
        return !input.bad() && text == expected;
    }

    static_assert(!std::is_copy_constructible_v<Workspace>);
    static_assert(std::is_nothrow_move_constructible_v<Workspace>);
} // namespace

int main()
{
    using namespace ue::development;
    try
    {
        Fixture fixture;
        SPolicy policy;
        const SWorkspacePolicy callbacks{&policy, Environment, Authorize};
        auto definition = Project();
        if (!definition)
            return EXIT_FAILURE;
        bool ok =
            Check(!Workspace::Open(std::move(*definition), fixture.Roots, {}), "missing policy");
        definition = Project();
        if (!definition)
            return EXIT_FAILURE;
        auto overlap = fixture.Roots;
        overlap[2] = overlap[1] / "nested";
        ok &= Check(!Workspace::Open(std::move(*definition), overlap, callbacks),
                    "overlapping roots");

        definition = Project();
        if (!definition)
            return EXIT_FAILURE;
        auto opened = Workspace::Open(std::move(*definition), fixture.Roots, callbacks);
        if (!opened)
        {
            std::cerr << "Workspace admission failed: " << opened.error().message() << '\n';
            return EXIT_FAILURE;
        }
        auto workspace = std::move(*opened);
        policy.ExpectedIncarnation = workspace.Incarnation();
        const auto input = Path("input.txt");
        const auto empty = Path("empty.txt");
        const auto result = Path("result.bin");
        const auto undeclared = Path("undeclared.bin");
        const auto partial = Path("partial.bin");
        const auto staged = Path("nested/staged.bin");
        const std::array bytes{std::byte{1}, std::byte{2}, std::byte{3}};
        const auto read = workspace.Read(EWorkspaceRole::Source, input, 3);
        ok &= Check(read && read->size() == 3 && (*read)[0] == std::byte{'a'},
                    "declared source read");
        const auto zero = workspace.Read(EWorkspaceRole::Source, empty, 0);
        ok &= Check(zero && zero->empty(), "empty read");
        ok &= Check(!workspace.Read(EWorkspaceRole::Source, input, 2), "read budget");
        ok &= Check(!opened->Read(EWorkspaceRole::Source, input, 3) && opened->Incarnation() == 0,
                    "moved workspace refused");
        ok &= Check(!workspace.Read(EWorkspaceRole::Source, undeclared, 3),
                    "undeclared source refused");
        ok &= Check(!workspace.Read(static_cast<EWorkspaceRole>(99), input, 3), "invalid role");

        policy.Permit = false;
        ok &= Check(workspace.Create(EWorkspaceRole::Output, result, bytes, 3).Phase ==
                            ECreatePhase::NotStarted &&
                        !fs::exists(fixture.Roots[2] / "result.bin"),
                    "denied creation has no effect");
        policy.Permit = true;
        policy.Stable = false;
        ok &= Check(!workspace.Read(EWorkspaceRole::Source, input, 3), "environment revocation");
        policy.Stable = true;
        ++policy.ExpectedIncarnation;
        ok &= Check(!workspace.Read(EWorkspaceRole::Source, input, 3),
                    "wrong workspace incarnation refused");
        policy.ExpectedIncarnation = workspace.Incarnation();
        policy.Requests = 0;
        policy.RefuseAt = 2;
        const auto revoked = workspace.Create(EWorkspaceRole::Output, result, bytes, 3);
        ok &= Check(policy.Requests == 2 && revoked.Phase == ECreatePhase::NotStarted &&
                        revoked.Error == std::errc::permission_denied &&
                        revoked.Cleanup == ECleanupStatus::NotNeeded &&
                        !fs::exists(fixture.Roots[2] / "result.bin"),
                    "revocation immediately before creation leaves no file");
        policy.RefuseAt = 0;

        ok &= Check(workspace.Create(EWorkspaceRole::Source, input, bytes, 3).Phase ==
                            ECreatePhase::NotStarted &&
                        Unchanged(fixture.Roots[0] / "input.txt", "abc"),
                    "source immutable through workspace");
        ok &= Check(workspace.Create(EWorkspaceRole::Output, undeclared, bytes, 3).Phase ==
                            ECreatePhase::NotStarted &&
                        !fs::exists(fixture.Roots[2] / "undeclared.bin"),
                    "undeclared output refused");
        ok &= Check(workspace.Create(EWorkspaceRole::Output, result, bytes, 2).Phase ==
                            ECreatePhase::NotStarted &&
                        !fs::exists(fixture.Roots[2] / "result.bin"),
                    "creation byte budget");
        const auto created = workspace.Create(EWorkspaceRole::Output, result, bytes, 3);
        ok &= Check(created.Phase == ECreatePhase::Completed && created.IdentityKnown &&
                        !created.Error && created.BytesWritten == 3 &&
                        created.Incarnation == workspace.Incarnation(),
                    "exclusive creation receipt");
        const std::array other{std::byte{9}};
        ok &= Check(workspace.Create(EWorkspaceRole::Output, result, other, 1).Phase ==
                        ECreatePhase::NotStarted,
                    "existing destination refused");
        const auto output = workspace.Read(EWorkspaceRole::Output, result, 3);
        ok &= Check(output && output->size() == bytes.size() && (*output)[0] == bytes[0],
                    "read declared output and no overwrite");
        ok &= Check(workspace.Create(EWorkspaceRole::Work, staged, bytes, 3).Phase ==
                        ECreatePhase::Completed,
                    "work file with authorized existing parent");
        ok &= Check(workspace.Create(EWorkspaceRole::Work, Path("absent/file"), bytes, 3).Phase ==
                            ECreatePhase::NotStarted &&
                        !fs::exists(fixture.Roots[1] / "absent"),
                    "no implicit directory creation");
        ok &= Check(workspace.Create(EWorkspaceRole::Output, Path("empty.bin"), {}, 0).Phase ==
                        ECreatePhase::Completed,
                    "empty creation");

        std::error_code linkError;
        fs::create_hard_link(fixture.Root / "outside" / "marker.txt", fixture.Roots[0] / "hard.txt",
                             linkError);
        if (linkError)
        {
            std::cerr << "Hardlink control unavailable: " << linkError.message() << '\n';
            ok = false;
        }
        else
            ok &= Check(!workspace.Read(EWorkspaceRole::Source, Path("hard.txt"), 16),
                        "hardlink refused");

        fs::create_symlink(fixture.Root / "outside" / "marker.txt", fixture.Roots[0] / "link.txt",
                           linkError);
        if (linkError)
        {
            std::cerr << "File symlink control unavailable: " << linkError.message() << '\n';
#if defined(__linux__)
            ok = false;
#endif
        }
        else
            ok &= Check(!workspace.Read(EWorkspaceRole::Source, Path("link.txt"), 16),
                        "file symlink refused");
        fs::create_directory_symlink(fixture.Root / "outside", fixture.Roots[0] / "linked",
                                     linkError);
        if (linkError)
        {
            std::cerr << "Directory symlink control unavailable: " << linkError.message() << '\n';
#if defined(__linux__)
            ok = false;
#endif
        }
        else
            ok &= Check(!workspace.Read(EWorkspaceRole::Source, Path("linked/marker.txt"), 16),
                        "directory symlink refused");

        fs::create_directory_symlink(fixture.Root / "outside", fixture.Roots[1] / "linked",
                                     linkError);
        if (linkError)
        {
            std::cerr << "Staging symlink control unavailable: " << linkError.message() << '\n';
            ok = false;
        }
        else
        {
            const auto redirected =
                workspace.Create(EWorkspaceRole::Work, Path("linked/new.bin"), bytes, 3);
            ok &= Check(redirected.Phase == ECreatePhase::NotStarted &&
                            !fs::exists(fixture.Root / "outside" / "new.bin"),
                        "linked staging parent cannot redirect creation");
        }

#if defined(__linux__)
        if (mkfifo((fixture.Roots[0] / "fifo.txt").c_str(), S_IRUSR | S_IWUSR) != 0)
            ok = Check(false, "FIFO positive control");
        else
            ok &= Check(!workspace.Read(EWorkspaceRole::Source, Path("fifo.txt"), 16),
                        "FIFO refused without blocking");

        fs::rename(fixture.Roots[0], fixture.Root / "old-source");
        fs::create_directory(fixture.Roots[0]);
        std::ofstream(fixture.Roots[0] / "input.txt", std::ios::binary) << "replacement";
        ok &= Check(!workspace.Read(EWorkspaceRole::Source, input, 16), "stale root refused");
#endif

        // Refuse the second write, after one chunk has actually been written.
        policy.Requests = 0;
        policy.RefuseAt = 4;
        const std::vector<std::byte> large(65537, std::byte{7});
        const auto incomplete =
            workspace.Create(EWorkspaceRole::Output, partial, large, large.size());
        policy.RefuseAt = 0;
        ok &= Check(
            incomplete.Phase == ECreatePhase::Incomplete && incomplete.IdentityKnown &&
                incomplete.Error && incomplete.Cleanup == ECleanupStatus::HostReviewRequired &&
                incomplete.RelativePath == "partial.bin" && incomplete.BytesWritten == 65536 &&
                fs::file_size(fixture.Roots[2] / "partial.bin") == 65536,
            "partial write receipt without implicit cleanup");

        ok &= Check(!workspace.Read(EWorkspaceRole::Output, partial, 65536),
                    "incomplete workspace refuses subsequent reads");
        ok &= Check(workspace.Create(EWorkspaceRole::Work, Path("after-error"), bytes, 3).Phase ==
                            ECreatePhase::NotStarted &&
                        !fs::exists(fixture.Roots[1] / "after-error"),
                    "incomplete workspace refuses subsequent writes");

        ok &= Check(Unchanged(fixture.Root / "outside" / "marker.txt", "outside"),
                    "outside marker unchanged");
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Workspace fixture error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
