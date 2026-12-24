#include <cstdlib>
#include <iostream>

#ifdef _WIN32
#include <Windows.h>
#include <userenv.h>
#else
#include <cerrno>
#include <cstdint>
#include <fcntl.h>
#include <linux/landlock.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace
{
#ifdef _WIN32

    void ProbeAppContainer()
    {
        PSID sid = nullptr;

        const HRESULT result =
            DeriveAppContainerSidFromAppContainerName(L"UniversalEngine.IsolationProbe", &sid);

        if (SUCCEEDED(result))
        {
            std::cout << "AppContainer SID derivation: " << (IsValidSid(sid) ? "OK" : "INVALID")
                      << '\n';

            FreeSid(sid);
        }
        else
        {
            std::cout << "AppContainer SID derivation: HRESULT="
                      << static_cast<unsigned long>(result) << '\n';
        }
    }

    void ProbeRestrictedToken()
    {
        HANDLE token = nullptr;

        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &token))
        {
            const auto error = GetLastError();

            std::cout << "Token acquisition failed: " << error << '\n';

            return;
        }

        HANDLE restricted = nullptr;

        const BOOL result = CreateRestrictedToken(token, DISABLE_MAX_PRIVILEGE, 0, nullptr, 0,
                                                  nullptr, 0, nullptr, &restricted);

        const auto error = result ? ERROR_SUCCESS : GetLastError();

        CloseHandle(token);

        if (result)
        {
            std::cout << "Restricted token creation: OK\n";

            CloseHandle(restricted);
        }
        else
        {
            std::cout << "Restricted token creation failed: " << error << '\n';
        }
    }

    void ProbeMitigation()
    {
        PROCESS_MITIGATION_DYNAMIC_CODE_POLICY policy{};

        if (GetProcessMitigationPolicy(GetCurrentProcess(), ProcessDynamicCodePolicy, &policy,
                                       sizeof(policy)))
        {
            std::cout << "Dynamic code mitigation query: OK\n"
                      << "ProhibitDynamicCode: " << policy.ProhibitDynamicCode << '\n';
        }
        else
        {
            const auto error = GetLastError();

            std::cout << "Mitigation query failed: " << error << '\n';
        }
    }

#else

    void ProbeSeccomp()
    {
        std::uint32_t action = SECCOMP_RET_ERRNO;

        const long result = syscall(SYS_seccomp, SECCOMP_GET_ACTION_AVAIL, 0U, &action);

        const int error = result == -1 ? errno : 0;

        std::cout << "Seccomp action availability: " << result << ", errno=" << error << '\n';

        const int mode = prctl(PR_GET_SECCOMP, 0L, 0L, 0L, 0L);

        const int modeError = mode == -1 ? errno : 0;

        std::cout << "Current seccomp mode: " << mode << ", errno=" << modeError << '\n';
    }

    void ProbeLandlock()
    {
        const long abi =
            syscall(SYS_landlock_create_ruleset, nullptr, 0, LANDLOCK_CREATE_RULESET_VERSION);

        const int abiError = abi == -1 ? errno : 0;

        std::cout << "Landlock ABI: " << abi << ", errno=" << abiError << '\n';

        if (abi < 1)
        {
            std::cout << "Landlock enforcement: UNAVAILABLE\n";

            return;
        }

        constexpr char Fixture[] = "ue-isolation-fixture.txt";

        const int original = open(Fixture, O_RDONLY | O_CLOEXEC);

        if (original == -1)
        {
            const int error = errno;

            std::cout << "Fixture acquisition failed: " << error << '\n';

            return;
        }

        std::cout << "Initial fixture access: OK\n";

        landlock_ruleset_attr ruleset{};

        ruleset.handled_access_fs = LANDLOCK_ACCESS_FS_READ_FILE;

        const long created = syscall(SYS_landlock_create_ruleset, &ruleset, sizeof(ruleset), 0U);

        if (created == -1)
        {
            const int error = errno;

            close(original);

            std::cout << "Landlock ruleset creation failed: " << error << '\n';

            return;
        }

        const int rulesetFd = static_cast<int>(created);

        if (prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) == -1)
        {
            const int error = errno;

            close(rulesetFd);
            close(original);

            std::cout << "no_new_privs activation failed: " << error << '\n';

            return;
        }

        std::cout << "no_new_privs activation: OK\n";

        const long restricted = syscall(SYS_landlock_restrict_self, rulesetFd, 0U);

        const int restrictError = restricted == -1 ? errno : 0;

        close(rulesetFd);

        if (restricted == -1)
        {
            close(original);

            std::cout << "Landlock restriction failed: " << restrictError << '\n';

            return;
        }

        const int fresh = open(Fixture, O_RDONLY | O_CLOEXEC);

        const int accessError = fresh == -1 ? errno : 0;

        if (fresh != -1)
        {
            close(fresh);
        }

        const bool denied = fresh == -1 && accessError == EACCES;

        std::cout << "New fixture access denied: " << (denied ? "OK" : "FAIL")
                  << ", errno=" << accessError << '\n';

        char value = '\0';

        const auto count = read(original, &value, 1);

        close(original);

        const bool retained = count == 1 && value == 'U';

        std::cout << "Existing descriptor readable: " << (retained ? "OK" : "FAIL") << '\n';

        std::cout << "Landlock enforcement: " << (denied && retained ? "OK" : "FAIL") << '\n';
    }

#endif
} // namespace

// This diagnostic reports feasibility, not a qualification verdict.
// A successful exit means the probe completed, not that isolation was enforced.
int main()
{
    std::cout << "Universal Engine Isolation Feasibility Probe\n";

#ifdef _WIN32

    ProbeAppContainer();
    ProbeRestrictedToken();
    ProbeMitigation();

#else

    ProbeSeccomp();
    ProbeLandlock();

#endif

    std::cout << "Isolation probe completed.\n";

    return EXIT_SUCCESS;
}
