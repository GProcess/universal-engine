#include "Service.hpp"

#include "Foreground.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string_view>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#elif defined(__linux__)
#include <csignal>
#include <grp.h>
#include <linux/capability.h>
#include <pthread.h>
#include <pwd.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace ue::host
{
    bool RunServiceLifecycle(const std::filesystem::path::value_type* config,
                             const SServiceAdapter& adapter) noexcept
    {
        if (!adapter.Authorize || !adapter.Report || !adapter.WaitForStop)
            return false;
        const auto report = [&](EServiceState state)
        { return adapter.Report(adapter.Context, state); };
        const auto fail = [&]
        {
            static_cast<void>(report(EServiceState::Failed));
            return false;
        };
        try
        {
            if (!report(EServiceState::Starting) || !adapter.Authorize(adapter.Context))
                return fail();
            Configuration configuration;
            if (config)
            {
                const auto parsed = ReadConfiguration(config);
                if (!parsed)
                    return fail();
                configuration = *parsed;
            }
            bool success = false;
            {
                ForegroundHost owner{configuration};
                if (!owner.Start())
                    return fail();

                // The initial supervised profile is idle: no listener, stdin,
                // submission, restored checkpoint or inherited authority.
                const bool ready = report(EServiceState::Ready);
                const bool requested = ready && adapter.WaitForStop(adapter.Context);
                const bool closed = owner.RequestStop();
                const auto snapshot = owner.Snapshot();
                const bool stopping = report(EServiceState::Stopping);
                success = ready && requested && closed && stopping &&
                          snapshot.State == EForegroundState::Stopped && !snapshot.Active;
            }
            // Destroy the owner before publishing terminal success or failure.
            return success ? report(EServiceState::Stopped) : fail();
        }
        catch (...)
        {
            return fail();
        }
    }

    namespace
    {
#ifdef _WIN32
        constexpr wchar_t ServiceName[] = L"UniversalEngine";
        constexpr wchar_t AccountName[] = L"NT SERVICE\\UniversalEngine";

        struct SWindowsService
        {
            const wchar_t* Config;
            HANDLE StopEvent;
            HANDLE FinishedEvent;
            SERVICE_STATUS_HANDLE Status = nullptr;
            std::atomic_bool Succeeded{false};
        };

        // The dispatcher and the service thread have distinct lifetimes.
        // The completion event guards destruction even if dispatch returns
        // as soon as the terminal SCM status is delivered.
        std::atomic<SWindowsService*> ActiveService{nullptr};

        bool Authorized(void*) noexcept
        {
            alignas(DWORD) std::array<std::byte, SECURITY_MAX_SID_SIZE> expected{};
            std::array<wchar_t, 256> domain{};
            DWORD sidBytes = static_cast<DWORD>(expected.size());
            DWORD domainChars = static_cast<DWORD>(domain.size());
            SID_NAME_USE use{};
            if (!LookupAccountNameW(nullptr, AccountName, expected.data(), &sidBytes, domain.data(),
                                    &domainChars, &use))
                return false;

            HANDLE token = nullptr;
            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
                return false;
            alignas(TOKEN_USER) std::array<std::byte, 256> user{};
            alignas(TOKEN_PRIVILEGES) std::array<std::byte, 1024> privileges{};
            TOKEN_ELEVATION elevation{};
            DWORD bytes = 0;
            bool valid =
                GetTokenInformation(token, TokenUser, user.data(), static_cast<DWORD>(user.size()),
                                    &bytes) != FALSE &&
                bytes >= sizeof(TOKEN_USER) &&
                EqualSid(reinterpret_cast<const TOKEN_USER*>(user.data())->User.Sid,
                         expected.data()) != FALSE &&
                GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &bytes) !=
                    FALSE &&
                elevation.TokenIsElevated == 0 &&
                GetTokenInformation(token, TokenPrivileges, privileges.data(),
                                    static_cast<DWORD>(privileges.size()), &bytes) != FALSE;
            LUID allowed{};
            if (valid)
                valid =
                    LookupPrivilegeValueW(nullptr, L"SeChangeNotifyPrivilege", &allowed) != FALSE;
            if (valid)
            {
                DWORD count = 0;
                constexpr auto offset = offsetof(TOKEN_PRIVILEGES, Privileges);
                std::memcpy(&count, privileges.data(), sizeof(count));
                valid = bytes >= offset && count <= (bytes - offset) / sizeof(LUID_AND_ATTRIBUTES);
                for (DWORD i = 0; valid && i < count; ++i)
                {
                    LUID_AND_ATTRIBUTES entry{};
                    std::memcpy(&entry, privileges.data() + offset + i * sizeof(entry),
                                sizeof(entry));
                    valid = entry.Luid.LowPart == allowed.LowPart &&
                            entry.Luid.HighPart == allowed.HighPart;
                }
            }
            const bool closed = CloseHandle(token) != FALSE;
            return valid && closed;
        }

        bool Report(void* context, EServiceState state) noexcept
        {
            const auto& service = *static_cast<SWindowsService*>(context);
            // Terminal SCM publication is deferred to ServiceMain until the
            // common owner and every local lifecycle object are destroyed.
            if (state == EServiceState::Stopped || state == EServiceState::Failed)
                return true;
            SERVICE_STATUS status{};
            status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
            switch (state)
            {
            case EServiceState::Starting:
                status.dwCurrentState = SERVICE_START_PENDING;
                status.dwCheckPoint = 1;
                status.dwWaitHint = 10000;
                break;
            case EServiceState::Ready:
                status.dwCurrentState = SERVICE_RUNNING;
                status.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
                break;
            case EServiceState::Stopping:
                status.dwCurrentState = SERVICE_STOP_PENDING;
                status.dwCheckPoint = 1;
                status.dwWaitHint = 10000;
                break;
            case EServiceState::Stopped:
            case EServiceState::Failed:
                return false;
            }
            return SetServiceStatus(service.Status, &status) != FALSE;
        }

        bool WaitForStop(void* context) noexcept
        {
            const auto& service = *static_cast<SWindowsService*>(context);
            return WaitForSingleObject(service.StopEvent, INFINITE) == WAIT_OBJECT_0;
        }

        DWORD WINAPI Control(DWORD control, DWORD, LPVOID, LPVOID context) noexcept
        {
            const auto& service = *static_cast<SWindowsService*>(context);
            if (control == SERVICE_CONTROL_INTERROGATE)
                return NO_ERROR;
            if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN)
                return SetEvent(service.StopEvent) ? NO_ERROR : GetLastError();
            return ERROR_CALL_NOT_IMPLEMENTED;
        }

        void WINAPI ServiceMain(DWORD argc, LPWSTR* argv) noexcept
        {
            auto* service = ActiveService.load();
            if (!service)
                return;
            service->Status = RegisterServiceCtrlHandlerExW(ServiceName, Control, service);
            if (service->Status)
            {
                const bool valid =
                    argc == 1 && argv && argv[0] && std::wstring_view{argv[0]} == ServiceName;
                const bool succeeded =
                    valid && RunServiceLifecycle(service->Config,
                                                 {service, Authorized, Report, WaitForStop});
                SERVICE_STATUS status{};
                status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
                status.dwCurrentState = SERVICE_STOPPED;
                status.dwWin32ExitCode = succeeded ? NO_ERROR : ERROR_SERVICE_SPECIFIC_ERROR;
                status.dwServiceSpecificExitCode = succeeded ? 0U : 1U;
                const bool reported = SetServiceStatus(service->Status, &status) != FALSE;
                service->Succeeded.store(succeeded && reported);
            }
            // No foreground work or resource cleanup follows terminal status.
            // Signal the dispatch owner only; it retains both event handles
            // until the dispatcher and this thread have finished using them.
            static_cast<void>(SetEvent(service->FinishedEvent));
        }
#elif defined(__linux__)
        struct SLinuxService
        {
            int Socket;
            sockaddr_un Address;
            socklen_t Length;
            sigset_t Signals;
        };

        bool Authorized(void*) noexcept
        {
            // A dedicated fixed account, not the current interactive user.
            // No saved root IDs, supplementary groups outside the primary
            // group, Linux capabilities or privilege escalation.
            std::array<char, 16384> storage{};
            passwd account{};
            passwd* found = nullptr;
            if (getpwnam_r("universal-engine", &account, storage.data(), storage.size(), &found) !=
                    0 ||
                !found || account.pw_uid == 0 || account.pw_gid == 0)
                return false;
            uid_t realUid{}, effectiveUid{}, savedUid{};
            gid_t realGid{}, effectiveGid{}, savedGid{};
            if (getresuid(&realUid, &effectiveUid, &savedUid) != 0 ||
                getresgid(&realGid, &effectiveGid, &savedGid) != 0 || realUid != account.pw_uid ||
                effectiveUid != realUid || savedUid != realUid || realGid != account.pw_gid ||
                effectiveGid != realGid || savedGid != realGid)
                return false;
            std::array<gid_t, 32> groups{};
            const int count = getgroups(static_cast<int>(groups.size()), groups.data());
            if (count < 0 || count > static_cast<int>(groups.size()))
                return false;
            for (int i = 0; i < count; ++i)
                if (groups[static_cast<std::size_t>(i)] != realGid)
                    return false;
            __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3, 0};
            std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> capabilities{};
            if (syscall(SYS_capget, &header, capabilities.data()) != 0 ||
                prctl(PR_GET_NO_NEW_PRIVS, 0L, 0L, 0L, 0L) != 1)
                return false;
            for (const auto& entry : capabilities)
                if (entry.effective != 0 || entry.permitted != 0 || entry.inheritable != 0)
                    return false;
            return true;
        }

        bool Report(void* context, EServiceState state) noexcept
        {
            const auto& service = *static_cast<SLinuxService*>(context);
            std::string_view message;
            switch (state)
            {
            case EServiceState::Starting:
                message = "STATUS=Starting";
                break;
            case EServiceState::Ready:
                message = "READY=1\nSTATUS=Ready";
                break;
            case EServiceState::Stopping:
                message = "STOPPING=1\nSTATUS=Stopping";
                break;
            case EServiceState::Stopped:
                message = "STATUS=Stopped";
                break;
            case EServiceState::Failed:
                message = "STATUS=Failed";
                break;
            }
            const auto sent =
                sendto(service.Socket, message.data(), message.size(), MSG_NOSIGNAL,
                       reinterpret_cast<const sockaddr*>(&service.Address), service.Length);
            return sent >= 0 && static_cast<std::size_t>(sent) == message.size();
        }

        bool WaitForStop(void* context) noexcept
        {
            const auto& service = *static_cast<SLinuxService*>(context);
            int signal = 0;
            return sigwait(&service.Signals, &signal) == 0 &&
                   (signal == SIGTERM || signal == SIGINT);
        }

        bool Prepare(SLinuxService& service) noexcept
        {
            const char* name = std::getenv("NOTIFY_SOCKET");
            if (!name)
                return false;
            const auto length = strnlen(name, sizeof(service.Address.sun_path));
            if (length < 2 || length >= sizeof(service.Address.sun_path) ||
                (name[0] != '/' && name[0] != '@'))
                return false;
            service.Address.sun_family = AF_UNIX;
            std::memcpy(service.Address.sun_path, name, length);
            const bool abstract = name[0] == '@';
            if (abstract)
                service.Address.sun_path[0] = '\0';
            service.Length = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + length +
                                                    (abstract ? 0 : 1));
            if (sigemptyset(&service.Signals) != 0 || sigaddset(&service.Signals, SIGTERM) != 0 ||
                sigaddset(&service.Signals, SIGINT) != 0 ||
                pthread_sigmask(SIG_BLOCK, &service.Signals, nullptr) != 0)
                return false;
            service.Socket = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
            return service.Socket >= 0;
        }
#endif
    } // namespace

    bool RunNativeService(const std::filesystem::path::value_type* config) noexcept
    {
#ifdef _WIN32
        SWindowsService service{config, CreateEventW(nullptr, TRUE, FALSE, nullptr),
                                CreateEventW(nullptr, TRUE, FALSE, nullptr)};
        if (!service.StopEvent || !service.FinishedEvent)
        {
            if (service.StopEvent)
                CloseHandle(service.StopEvent);
            if (service.FinishedEvent)
                CloseHandle(service.FinishedEvent);
            return false;
        }
        SWindowsService* expected = nullptr;
        if (!ActiveService.compare_exchange_strong(expected, &service))
        {
            CloseHandle(service.StopEvent);
            CloseHandle(service.FinishedEvent);
            return false;
        }
        wchar_t name[] = L"UniversalEngine";
        SERVICE_TABLE_ENTRYW table[] = {{name, ServiceMain}, {nullptr, nullptr}};
        const bool dispatched = StartServiceCtrlDispatcherW(table) != FALSE;
        const bool finished =
            dispatched && WaitForSingleObject(service.FinishedEvent, INFINITE) == WAIT_OBJECT_0;
        ActiveService.store(nullptr);
        const bool stopClosed = CloseHandle(service.StopEvent) != FALSE;
        const bool finishClosed = CloseHandle(service.FinishedEvent) != FALSE;
        return finished && service.Succeeded.load() && stopClosed && finishClosed;
#elif defined(__linux__)
        SLinuxService service{};
        if (!Prepare(service))
            return false;
        const bool succeeded =
            RunServiceLifecycle(config, {&service, Authorized, Report, WaitForStop});
        // The standalone process exits after this call; never unblock pending
        // termination signals or transfer this mask to a caller.
        const bool closed = close(service.Socket) == 0;
        return succeeded && closed;
#else
        static_cast<void>(config);
        return false;
#endif
    }
} // namespace ue::host
