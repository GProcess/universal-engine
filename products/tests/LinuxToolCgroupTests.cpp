#include "../development/src/LinuxToolCgroup.hpp"

#if defined(__linux__)
#include <cstdlib>
#include <iostream>
#include <type_traits>

namespace
{
    using namespace ue::development::detail;
    using namespace ue::development::detail::linux_cgroup;
    static_assert(!std::is_copy_constructible_v<LinuxToolCgroup>);
    static_assert(std::is_nothrow_move_constructible_v<LinuxToolCgroup>);

    bool Check(bool result, const char* message)
    {
        if (!result)
            std::cerr << "Failed: " << message << '\n';
        return result;
    }

    bool Attest(void* raw, const LinuxCgroupIdentity&) noexcept
    {
        return *static_cast<const bool*>(raw);
    }
} // namespace

int main()
{
    bool ok = Check(Number("0\n") == 0 && Number("128\n") == 128,
                    "exact unsigned control values");
    ok &= Check(!Number("max\n") && !Number("-1\n") && !Number("1 2\n") &&
                    !Number("18446744073709551616\n") && !Number("\n"),
                "unbounded or malformed values refused");
    ok &= Check(Field("populated 0\nfrozen 0\n", "populated") == 0 &&
                    Field("populated 1\nfrozen 0\n", "populated") == 1,
                "empty and populated observations");
    ok &= Check(!Field("populated 0\npopulated 1\n", "populated") &&
                    !Field("frozen 0\n", "populated") && !Field("populated 1", "populated") &&
                    !Field("populated max\n", "populated"), "ambiguous or malformed events");
    bool permitted = true;
    const SLinuxCgroupPolicy policy{&permitted, Attest};
    ok &= Check(!LinuxToolCgroup::Open("/tmp", {}, 1, {}), "missing host attestation");
    ok &= Check(!LinuxToolCgroup::Open("relative", {}, 1, policy), "relative path refused");
    ok &= Check(!LinuxToolCgroup::Open("/tmp", {}, 0, policy), "zero limit refused");
    permitted = false;
    ok &= Check(!LinuxToolCgroup::Open("/sys/fs/cgroup", {}, 1, policy), "host denial");
    permitted = true;
    struct stat identity{};
    if (::stat("/tmp", &identity) != 0)
        return EXIT_FAILURE;
    const LinuxCgroupIdentity temp{static_cast<std::uint64_t>(identity.st_dev),
                                   static_cast<std::uint64_t>(identity.st_ino)};
    ok &= Check(!LinuxToolCgroup::Open("/tmp", temp, 1, policy), "non-cgroup filesystem refused");
    ok &= Check(!LinuxToolCgroup::Open("/sys/fs/cgroup", {}, 1, policy), "wrong identity refused");
    struct statvfs mount{};
    if (::stat("/sys/fs/cgroup", &identity) == 0 &&
        ::statvfs("/sys/fs/cgroup", &mount) == 0 && (mount.f_flag & ST_RDONLY) != 0)
    {
        const LinuxCgroupIdentity actual{static_cast<std::uint64_t>(identity.st_dev),
                                         static_cast<std::uint64_t>(identity.st_ino)};
        ok &= Check(!LinuxToolCgroup::Open("/sys/fs/cgroup", actual, 1, policy),
                    "read-only cgroup refused even with matching identity");
    }
    // No cgroup creation, controller mutation, migration, kill or child launch.
    // Positive qualification requires a separately provisioned isolated leaf.
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
#endif
