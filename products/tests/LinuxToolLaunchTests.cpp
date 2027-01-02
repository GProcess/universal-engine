#include "../development/src/LinuxToolLaunch.hpp"

#if defined(__linux__)
#include <cstdlib>
#include <iostream>
#include <type_traits>

namespace
{
    using namespace ue::development::detail;
    using namespace ue::development::detail::linux_tool;
    static_assert(!std::is_copy_constructible_v<Child>);
    static_assert(!std::is_move_constructible_v<Invocation>);

    bool Check(bool value, const char* message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }
} // namespace

int main()
{
    SToolRequest request;
    request.Tool.Executable = "/trusted/tool";
    request.WorkingDirectory = "/trusted/work";
    request.Arguments = {"", "a b", "a\"b", "ends\\", "\xc3\xa9"};
    request.Environment = {{"NAME", ""}, {"OTHER", "a=b"}};
    const Invocation invocation{request};
    bool ok = Check(std::string_view(invocation.Executable()) == "/trusted/tool" &&
                        std::string_view(invocation.Directory()) == "/trusted/work",
                    "explicit paths");
    ok &= Check(std::string_view(invocation.Argv()[0]) == "/trusted/tool" &&
                    invocation.Argv()[6] == nullptr,
                "exact argv0 and terminator");
    for (std::size_t index = 0; index < request.Arguments.size(); ++index)
        ok &= Check(std::string_view(invocation.Argv()[index + 1]) == request.Arguments[index],
                    "argument bytes preserved");
    ok &= Check(std::string_view(invocation.Envp()[0]) == "NAME=" &&
                    std::string_view(invocation.Envp()[1]) == "OTHER=a=b" &&
                    invocation.Envp()[2] == nullptr,
                "explicit environment");
    const SToolRequest empty;
    const Invocation noEnvironment{empty};
    ok &= Check(noEnvironment.Envp()[0] == nullptr, "empty environment is not inherited");

    Descriptor reader;
    Descriptor writer;
    if (!Pipe(reader, writer, true))
        return EXIT_FAILURE;
    ok &= Check(reader.Get() >= 3 && writer.Get() >= 3 &&
                    (::fcntl(reader.Get(), F_GETFD) & FD_CLOEXEC) != 0 &&
                    (::fcntl(writer.Get(), F_GETFD) & FD_CLOEXEC) != 0 &&
                    (::fcntl(reader.Get(), F_GETFL) & O_NONBLOCK) != 0 &&
                    (::fcntl(writer.Get(), F_GETFL) & O_NONBLOCK) == 0,
                "nonblocking private reader and blocking child writer");
    std::array<char, 3> buffer{};
    ok &= Check(::read(reader.Get(), buffer.data(), buffer.size()) < 0 && errno == EAGAIN,
                "empty live pipe would block");
    const std::array<char, 3> bytes{'a', '\0', 'b'};
    ok &= Check(::write(writer.Get(), bytes.data(), bytes.size()) == 3 &&
                    ::read(reader.Get(), buffer.data(), buffer.size()) == 3 && buffer == bytes,
                "binary stream identity");
    writer.Reset();
    ok &=
        Check(::read(reader.Get(), buffer.data(), buffer.size()) == 0, "EOF distinct from EAGAIN");
    Child child;
    ok &= Check(child.Prepare().has_value() && !child.Created() && !child.MayHaveRun() &&
                    child.Observe().has_value(),
                "native resources prepared without creation");
    ok &= Check(!child.Prepare(), "single-use native resource preparation");
    // No clone, cgroup mutation or execution occurs in this fixture.
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
#endif
