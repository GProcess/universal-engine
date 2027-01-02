// Fixed trusted fixture. Never write a controller or attempt a migration.
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <unistd.h>

namespace
{
    namespace fs = std::filesystem;

    bool Denied(const fs::path& path)
    {
        const int fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0)
            return errno == EACCES || errno == EPERM || errno == EROFS;
        ::close(fd);
        return false;
    }

    bool Confined(const fs::path& leaf)
    {
        // Require the unified hierarchy and the same view as the host.
        std::ifstream membership("/proc/self/cgroup");
        std::string line;
        if (!std::getline(membership, line) || !line.starts_with("0::/") || line == "0::/" ||
            "/sys/fs/cgroup" + line.substr(3) != leaf.native() ||
            membership.peek() != std::char_traits<char>::eof())
            return false;
        for (const auto& directory : {leaf, leaf.parent_path()})
            if (!Denied(directory / "cgroup.procs") || !Denied(directory / "cgroup.threads"))
                return false;
        return Denied(leaf / "pids.max") && Denied(leaf / "cgroup.kill") &&
               Denied(leaf / "cgroup.subtree_control");
    }

    int Tree(const fs::path& leaf)
    {
        // Root exits only once the descendant has repeated the policy probes.
        int ready[2]{};
        if (::pipe(ready) != 0)
            return 10;
        const auto pid = ::fork();
        if (pid < 0)
            return 11;
        if (pid == 0)
        {
            ::close(ready[0]);
            ::alarm(30);
            if (!Confined(leaf) || ::write(ready[1], "D", 1) != 1)
                ::_exit(12);
            ::close(ready[1]);
            for (;;)
                ::pause();
        }
        ::close(ready[1]);
        char value{};
        const bool ok = ::read(ready[0], &value, 1) == 1 && value == 'D';
        ::close(ready[0]);
        return ok ? 23 : 13;
    }
} // namespace

int main(int argc, char** argv)
{
    if (argc != 5 || std::string_view(argv[3]) != "" || std::string_view(argv[4]) != "a b" ||
        !environ[0] || std::string_view(environ[0]) != "UE_FIXTURE=1" || environ[1])
        return 2;
    ::alarm(30);
    char input{};
    if (::read(STDIN_FILENO, &input, 1) != 0 || !Confined(argv[2]))
        return 3;
    const std::string_view mode = argv[1];
    if (mode == "tree")
        return Tree(argv[2]);
    if (mode == "output")
    {
        // Exceed ordinary pipe capacity. Keep both writers open until stopped.
        std::array<char, 4096> block{};
        for (unsigned index = 0; index < 64; ++index)
            if (::write(STDOUT_FILENO, block.data(), block.size()) != 4096 ||
                ::write(STDERR_FILENO, block.data(), block.size()) != 4096)
                return 4;
        for (;;)
            ::pause();
    }
    if (mode != "sample" || ::write(STDOUT_FILENO, "a\0b", 3) != 3 ||
        ::write(STDERR_FILENO, "x\0y", 3) != 3)
        return 5;
    return 17;
}
