#include <ue/development/Project.hpp>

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

    template <typename T> concept CRvalueText = requires(T&& value) { std::move(value).Text(); };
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
    bool ok = Check(project && project->HasValue() && project->Id().Text() == "demo.extension" &&
                        project->Version().Major == 1 && project->Inputs().size() == 1 &&
                        project->Inputs()[0].Text() == "src/Main.cpp" &&
                        project->Outputs().size() == 1,
                    "parsed owned definition");
    if (project)
    {
        auto moved = std::move(*project);
        ok &= Check(!project->HasValue() && moved.HasValue(), "move invalidates source");
    }
    for (const auto text : {
             R"({})",
             R"({"schema":1,"id":"demo.extension","version":"1.0.0","inputs":[]})",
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
    const auto unsupported =
        ParseProject(R"({"schema":2,"id":"demo.extension","version":"1.0.0","inputs":[],"outputs":[]})");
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
    for (const auto name : {"../a", "C:/file", "a/COM1", "a/../b", "/a", "a\\b", ".a"})
        ok &= Check(!ProjectRelativePath::Parse(name), name);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
