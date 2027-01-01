#include <ue/development/Project.hpp>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace
{
    using namespace ue::development;

    bool Check(bool value, std::string_view message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }

    template <typename T>
    concept CRvalueText = requires(T&& value) { std::move(value).Text(); };
    static_assert(!CRvalueText<ProjectId>);
    static_assert(!CRvalueText<ProjectRelativePath>);
    static_assert(!std::is_copy_constructible_v<ProjectDefinition>);
    static_assert(std::is_nothrow_move_constructible_v<ProjectDefinition>);
} // namespace

int main()
{
    using namespace ue::development;
    constexpr std::string_view valid =
        R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":["src/Main.cpp"],"outputs":["extension.dll"]})";
    auto project = ParseProject(valid);
    bool ok =
        Check(project && project->HasValue() && project->Id().Text() == "demo.extension" &&
                  project->Version().Major == 1 && project->Inputs().size() == 1 &&
                  project->Inputs()[0].Text() == "src/Main.cpp" && project->Outputs().size() == 1,
              "parsed owned definition");
    if (project)
    {
        auto moved = std::move(*project);
        ok &= Check(!project->HasValue() && moved.HasValue(), "move invalidates source");
    }
    for (
        const auto text :
        {R"({})", R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":[],"extra":0})",
         R"({"schema":1,"\u0073chema":1,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":[]})",
         R"({"schema":1.0,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"01.0.0","inputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"4294967296.0.0","inputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":["a","A"],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":["a","A/b"],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":["a\u0000b"],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[[]],"outputs":[]})"})
        ok &= Check(!ParseProject(text), text);
    const auto unsupported = ParseProject(
        R"({"schema":2,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":[]})");
    ok &= Check(!unsupported && unsupported.error() == std::errc::operation_not_supported,
                "unsupported schema");
    ok &= Check(!ParseProject(std::string{valid} + " true") &&
                    !ParseProject(std::string{"\xef\xbb\xbf"} + std::string{valid}) &&
                    !ParseProject(std::string(MaximumProjectBytes + 1, ' ')),
                "document boundaries");
    auto id = ProjectId::Parse("demo.extension");
    auto path = ProjectRelativePath::Parse("src/Main.cpp");
    if (!id || !path)
        return EXIT_FAILURE;
    std::vector<ProjectRelativePath> inputs;
    inputs.push_back(std::move(*path));
    auto typed = ProjectDefinition::Create(std::move(*id), {1, 0, 0}, std::move(inputs), {});
    ok &= Check(typed && typed->HasValue() && typed->Inputs().size() == 1 && path->Text().empty(),
                "typed factory and ownership");
    ok &= Check(!ProjectDefinition::Create(std::move(*id), {}, {}, {}), "moved ID refused");
    auto otherId = ProjectId::Parse("demo.extension");
    auto parent = ProjectRelativePath::Parse("Src");
    auto child = ProjectRelativePath::Parse("src/Main.cpp");
    if (!otherId || !parent || !child)
        return EXIT_FAILURE;
    const auto collision =
        ProjectDefinition::Create(std::move(*otherId), {1, 0, 0}, {}, {*child, *parent});
    ok &= Check(!collision && collision.error() == std::errc::invalid_argument,
                "typed output rejects folded directory collision in reverse order");
    for (const auto name : {"../a", "C:/file", "a/COM1", "a/../b", "/a", "a\\b", ".a"})
        ok &= Check(!ProjectRelativePath::Parse(name), name);
    const std::string prefix = R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[)";
    const std::string suffix = R"(],"outputs":[]})";
    std::string maximum = prefix;
    for (std::size_t index = 0; index < MaximumProjectPaths; ++index)
    {
        if (index != 0)
            maximum += ',';
        maximum += "\"file" + std::to_string(index) + "\"";
    }
    const auto full = ParseProject(maximum + suffix);
    ok &= Check(full && full->Inputs().size() == MaximumProjectPaths, "path count boundary");
    const auto excess = ParseProject(maximum + ",\"extra\"" + suffix);
    ok &= Check(!excess && excess.error() == std::errc::value_too_large, "path count excess");
    std::string padded{valid};
    padded.resize(MaximumProjectBytes, ' ');
    ok &= Check(ParseProject(padded).has_value(), "exact document byte budget");
    padded += ' ';
    ok &= Check(!ParseProject(padded), "document byte budget exceeded");
    ok &= Check(ProjectId::Parse("a." + std::string(125, 'b')).has_value() &&
                    !ProjectId::Parse("a." + std::string(126, 'b')),
                "identity length boundary");
    ok &= Check(ProjectRelativePath::Parse(std::string(127, 'a')).has_value() &&
                    !ProjectRelativePath::Parse(std::string(128, 'a')),
                "component length boundary");
    std::string depth = "a";
    for (unsigned index = 1; index < 32; ++index)
        depth += "/a";
    ok &= Check(ProjectRelativePath::Parse(depth).has_value() &&
                    !ProjectRelativePath::Parse(depth + "/a"),
                "path depth boundary");
    std::string longest = "a";
    for (unsigned index = 0; index < 7; ++index)
        longest += "/" + std::string(127, 'b');
    longest += "/" + std::string(126, 'c');
    const auto exactPath = ParseProject(prefix + "\"" + longest + "\"" + suffix);
    const auto overPath = ParseProject(prefix + "\"" + longest + "c\"" + suffix);
    ok &= Check(longest.size() == 1024 && exactPath && exactPath->Inputs().size() == 1 &&
                    exactPath->Inputs()[0].Text() == longest && !overPath &&
                    overPath.error() == std::errc::filename_too_long,
                "path byte limit independent of component length");
    const auto largestVersion = ParseProject(
        R"({"schema":1,"id":"demo.extension","version":"4294967295.4294967295.4294967295","inputs":[],"outputs":[]})");
    ok &= Check(largestVersion && largestVersion->Version().Major == UINT32_MAX, "maximum version");
    for (
        const auto text :
        {R"({"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":[]})",
         R"({"schema":1,"version":"1.0.0","inputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","inputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","outputs":[]})",
         R"({"schema":1,"id":"demo.extension","id":"demo.other","version":"1.0.0","inputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","version":"2.0.0","inputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[],"inputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":[],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":["a","A/b"]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":{}})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":["a",],"outputs":[]})",
         R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":[]}/* comment */)"})
        ok &= Check(!ParseProject(text), text);
    std::string malformed{valid};
    malformed += '\0';
    ok &= Check(!ParseProject(malformed), "raw embedded NUL");
    malformed = std::string{valid};
    malformed += "\xc0\x80";
    ok &= Check(!ParseProject(malformed), "invalid UTF-8");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
