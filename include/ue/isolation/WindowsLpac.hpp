#pragma once

#include <ue/isolation/Admission.hpp>
#include <ue/isolation/detail/WindowsJob.hpp>
#include <ue/isolation/detail/WindowsToken.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <ue/boundary/LocalEndpoint.hpp>
#include <ue/execution/Temporal.hpp>

#include <bcrypt.h>
#include <objbase.h>
#include <sddl.h>
#include <userenv.h>
#endif

namespace ue::isolation
{
    // Independent profile identity: never convertible to the strict profile.
    inline constexpr SVersion WindowsLpacProfileV1{1, 0, 0};

    struct SWindowsLpacRequest
    {
        SVersion Version{};
        ESubjectTrust Trust = ESubjectTrust::Untrusted;
        std::wstring Executable;
        std::wstring PackageName;
        SubjectIdentity ArtifactSha256{};
        std::uint64_t EnvironmentRevision = 0;
        std::uint64_t JobCommitBytes = 0;
        std::uint64_t JobUserTimeMilliseconds = 0;
        std::uint32_t SupervisionMilliseconds = 0;
    };

    enum class EWindowsLpacPhase
    {
        Request,
        InitialAuthority,
        Preparation,
        Verification,
        FinalAuthority,
        FinalVerification,
        Start,
        Wait,
        Cleanup
    };

    struct SWindowsLpacFailure
    {
        EWindowsLpacPhase Phase;
        std::error_code Error;
        bool SubjectMayHaveRun = false;
        std::error_code CleanupError{};
        const char* NativeCheck = nullptr; // Static diagnostic label, not a resource name.
    };

    struct SWindowsLpacReceipt
    {
        std::uint32_t ExitCode = 0;
        bool SupervisionExpired = false;
    };

    using WindowsLpacAuthorize = bool (*)(const SWindowsLpacRequest&, EWindowsLpacPhase,
                                          void*) noexcept;

    struct SWindowsLpacPolicy
    {
        // Both callbacks must approve at both gates. Environment attests
        // host-provisioned identity, ACLs, trusted bootstrap and immutable
        // path namespace; authorization includes termination on abandonment.
        WindowsLpacAuthorize Authorize = nullptr;
        WindowsLpacAuthorize Environment = nullptr;
        void* Context = nullptr;
    };

    namespace detail
    {
        [[nodiscard]] inline std::unexpected<SWindowsLpacFailure>
        WindowsLpacRefuse(EWindowsLpacPhase phase, std::error_code error, bool ran = false,
                          std::error_code cleanup = {}, const char* check = nullptr) noexcept
        {
            return std::unexpected(SWindowsLpacFailure{phase, error, ran, cleanup, check});
        }

        [[nodiscard]] inline bool ValidPackageName(const std::wstring& name) noexcept
        {
            if (name.empty() || name.size() > 64)
                return false;
            for (const auto character : name)
            {
                const bool letter = (character >= L'a' && character <= L'z') ||
                                    (character >= L'A' && character <= L'Z');
                if (!letter && !(character >= L'0' && character <= L'9') && character != L'.' &&
                    character != L'_' && character != L'-')
                    return false;
            }
            return true;
        }

        [[nodiscard]] inline bool ValidImagePath(const std::wstring& path) noexcept
        {
            if (path.size() < 7 || path.size() >= 260 || path[1] != L':' || path[2] != L'\\')
                return false;
            if (!((path[0] >= L'a' && path[0] <= L'z') || (path[0] >= L'A' && path[0] <= L'Z')))
                return false;
            for (std::size_t index = 3; index < path.size(); ++index)
            {
                const auto character = path[index];
                if (character < L' ' || character == L':' || character == L'"' ||
                    character == L'/' || character == L'*' || character == L'?' ||
                    character == L'<' || character == L'>' || character == L'|')
                    return false;
            }
            return true;
        }

        [[nodiscard]] inline bool
        ValidWindowsLpacRequest(const SWindowsLpacRequest& request) noexcept
        {
            const auto trust = request.Trust;
            return SameVersion(request.Version, WindowsLpacProfileV1) &&
                   (trust == ESubjectTrust::Trusted || trust == ESubjectTrust::Untrusted) &&
                   ValidImagePath(request.Executable) && ValidPackageName(request.PackageName) &&
                   HasIdentity(request.ArtifactSha256) && request.EnvironmentRevision != 0 &&
                   ValidWindowsJobLimits(
                       {request.JobCommitBytes, request.JobUserTimeMilliseconds, 1}) &&
                   request.SupervisionMilliseconds != 0 &&
                   request.SupervisionMilliseconds < 0xffffffffU;
        }

        [[nodiscard]] inline bool WindowsLpacAuthorized(const SWindowsLpacRequest& request,
                                                        SWindowsLpacPolicy policy,
                                                        EWindowsLpacPhase phase) noexcept
        {
            return policy.Authorize && policy.Environment &&
                   policy.Authorize(request, phase, policy.Context) &&
                   policy.Environment(request, phase, policy.Context);
        }

#if defined(_WIN32)
        [[nodiscard]] inline std::error_code WindowsLpacNativeError() noexcept
        {
            return {static_cast<int>(::GetLastError()), std::system_category()};
        }

        struct WindowsLpacHandle
        {
            explicit WindowsLpacHandle(HANDLE value = nullptr) noexcept : Value(value)
            {
            }
            WindowsLpacHandle(const WindowsLpacHandle&) = delete;
            WindowsLpacHandle& operator=(const WindowsLpacHandle&) = delete;
            ~WindowsLpacHandle()
            {
                if (Value && Value != INVALID_HANDLE_VALUE)
                    ::CloseHandle(Value);
            }
            HANDLE Value;
        };

        // Read a bounded, pinned local image. Native hash failures are I/O errors.
        [[nodiscard]] inline TResult<SubjectIdentity> HashWindowsImage(HANDLE file) noexcept
        {
            constexpr auto failure = std::errc::io_error;
            LARGE_INTEGER bytes{};
            if (!::GetFileSizeEx(file, &bytes))
                return std::unexpected(WindowsLpacNativeError());
            if (bytes.QuadPart <= 0 || bytes.QuadPart > 128LL * 1024 * 1024)
                return std::unexpected(std::make_error_code(std::errc::file_too_large));
            LARGE_INTEGER zero{};
            if (!::SetFilePointerEx(file, zero, nullptr, FILE_BEGIN))
                return std::unexpected(WindowsLpacNativeError());

            struct Algorithm
            {
                BCRYPT_ALG_HANDLE Value = nullptr;
                ~Algorithm()
                {
                    if (Value)
                        ::BCryptCloseAlgorithmProvider(Value, 0);
                }
            } algorithm;
            struct Hash
            {
                BCRYPT_HASH_HANDLE Value = nullptr;
                ~Hash()
                {
                    if (Value)
                        ::BCryptDestroyHash(Value);
                }
            } hash;
            if (::BCryptOpenAlgorithmProvider(&algorithm.Value, BCRYPT_SHA256_ALGORITHM, nullptr,
                                              0) < 0 ||
                ::BCryptCreateHash(algorithm.Value, &hash.Value, nullptr, 0, nullptr, 0, 0) < 0)
                return std::unexpected(std::make_error_code(failure));

            std::unique_ptr<std::array<UCHAR, 16384>> buffer;
            try
            {
                buffer = std::make_unique<std::array<UCHAR, 16384>>();
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            std::uint64_t total = 0;
            for (;;)
            {
                DWORD count = 0;
                if (!::ReadFile(file, buffer->data(), static_cast<DWORD>(buffer->size()), &count,
                                nullptr))
                    return std::unexpected(WindowsLpacNativeError());
                if (!count)
                    break;
                total += count;
                if (total > static_cast<std::uint64_t>(bytes.QuadPart) ||
                    ::BCryptHashData(hash.Value, buffer->data(), count, 0) < 0)
                    return std::unexpected(std::make_error_code(failure));
            }
            SubjectIdentity result{};
            if (total != static_cast<std::uint64_t>(bytes.QuadPart) ||
                ::BCryptFinishHash(hash.Value, reinterpret_cast<PUCHAR>(result.data()),
                                   static_cast<ULONG>(result.size()), 0) < 0)
                return std::unexpected(std::make_error_code(failure));
            return result;
        }

        [[nodiscard]] inline bool SameWindowsPath(const wchar_t* left,
                                                  const wchar_t* right) noexcept
        {
            return ::CompareStringOrdinal(left, -1, right, -1, TRUE) == CSTR_EQUAL;
        }

        [[nodiscard]] inline TResult<void> VerifyWindowsImage(HANDLE file,
                                                              const std::wstring& path) noexcept
        {
            BY_HANDLE_FILE_INFORMATION information{};
            if (!::GetFileInformationByHandle(file, &information))
                return std::unexpected(WindowsLpacNativeError());
            if (::GetFileType(file) != FILE_TYPE_DISK ||
                (information.dwFileAttributes &
                 (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            std::array<wchar_t, 264> canonical{};
            const auto count = ::GetFinalPathNameByHandleW(file, canonical.data(),
                                                           static_cast<DWORD>(canonical.size()), 0);
            if (!count)
                return std::unexpected(WindowsLpacNativeError());
            if (count < 4 || count >= canonical.size() ||
                std::wstring_view{canonical.data(), 4} != L"\\\\?\\" ||
                !SameWindowsPath(canonical.data() + 4, path.c_str()))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            return {};
        }

        [[nodiscard]] inline TResult<void>
        VerifyWindowsProcessImage(HANDLE process, HANDLE pinned, const std::wstring& path) noexcept
        {
            std::array<wchar_t, 260> image{};
            DWORD count = static_cast<DWORD>(image.size());
            if (!::QueryFullProcessImageNameW(process, 0, image.data(), &count))
                return std::unexpected(WindowsLpacNativeError());
            if (count >= image.size() || !SameWindowsPath(image.data(), path.c_str()))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            const WindowsLpacHandle current{::CreateFileW(image.data(), GENERIC_READ,
                                                          FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                                          FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
            if (current.Value == INVALID_HANDLE_VALUE)
                return std::unexpected(WindowsLpacNativeError());
            const auto verified = VerifyWindowsImage(current.Value, path);
            if (!verified)
                return verified;
            BY_HANDLE_FILE_INFORMATION expected{};
            BY_HANDLE_FILE_INFORMATION actual{};
            if (!::GetFileInformationByHandle(pinned, &expected) ||
                !::GetFileInformationByHandle(current.Value, &actual))
                return std::unexpected(WindowsLpacNativeError());
            if (actual.dwVolumeSerialNumber != expected.dwVolumeSerialNumber ||
                actual.nFileIndexHigh != expected.nFileIndexHigh ||
                actual.nFileIndexLow != expected.nFileIndexLow)
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            return {};
        }

        // Internal composition for an explicitly selected mediated profile.
        // The closed public profile always supplies no mediation.
        struct SWindowsLpacMediation
        {
            boundary::LocalEndpoint* Peer;
            execution::Deadline Deadline;
            TResult<void> (*Serve)(void*) noexcept;
            void* Context;
        };

        struct WindowsLpacRunner
        {
            static std::expected<SWindowsLpacReceipt, SWindowsLpacFailure>
            Run(const SWindowsLpacRequest& request, SWindowsLpacPolicy policy,
                SWindowsLpacMediation* mediation = nullptr)
            {
                using enum EWindowsLpacPhase;
                const auto denied = std::make_error_code(std::errc::permission_denied);
                const bool mediated = mediation != nullptr;
                WindowsLpacHandle inherited;
                if (mediated)
                {
                    if (!mediation->Peer || !mediation->Peer->HasValue() || !mediation->Serve ||
                        execution::IsExpired(mediation->Deadline,
                                             execution::MonotonicClock::now()) ||
                        ::GetFileType(mediation->Peer->Native()) != FILE_TYPE_PIPE)
                        return WindowsLpacRefuse(Preparation, denied, false, {},
                                                 "mediation.channel");
                    if (!::DuplicateHandle(::GetCurrentProcess(), mediation->Peer->Native(),
                                           ::GetCurrentProcess(), &inherited.Value, 0, TRUE,
                                           DUPLICATE_SAME_ACCESS))
                        return WindowsLpacRefuse(Preparation, WindowsLpacNativeError(), false, {},
                                                 "mediation.duplicate");
                    DWORD handleFlags = 0;
                    if (!::GetHandleInformation(inherited.Value, &handleFlags) ||
                        handleFlags != HANDLE_FLAG_INHERIT)
                        return WindowsLpacRefuse(Preparation, denied, false, {},
                                                 "mediation.handle");
                    mediation->Peer->Close();
                }
                const std::array root{request.Executable[0], L':', L'\\', L'\0'};
                if (::GetDriveTypeW(root.data()) != DRIVE_FIXED)
                    return WindowsLpacRefuse(Preparation, denied);
                const WindowsLpacHandle pinned{
                    ::CreateFileW(request.Executable.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                  nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
                if (pinned.Value == INVALID_HANDLE_VALUE)
                    return WindowsLpacRefuse(Preparation, WindowsLpacNativeError());
                const auto identity = VerifyWindowsImage(pinned.Value, request.Executable);
                if (!identity)
                    return WindowsLpacRefuse(Preparation, identity.error());
                const auto hash = HashWindowsImage(pinned.Value);
                if (!hash)
                    return WindowsLpacRefuse(Preparation, hash.error());
                if (*hash != request.ArtifactSha256)
                    return WindowsLpacRefuse(Preparation, denied);

                struct PackageSid
                {
                    PSID Value = nullptr;
                    ~PackageSid()
                    {
                        if (Value)
                            ::FreeSid(Value);
                    }
                } package;
                const auto derived = ::DeriveAppContainerSidFromAppContainerName(
                    request.PackageName.c_str(), &package.Value);
                if (FAILED(derived))
                    return WindowsLpacRefuse(Preparation,
                                             {static_cast<int>(derived), std::system_category()});

                struct SidText
                {
                    LPWSTR Value = nullptr;
                    ~SidText()
                    {
                        if (Value)
                            ::LocalFree(Value);
                    }
                } sidText;
                if (!::ConvertSidToStringSidW(package.Value, &sidText.Value))
                    return WindowsLpacRefuse(Preparation, WindowsLpacNativeError());
                struct Folder
                {
                    PWSTR Value = nullptr;
                    ~Folder()
                    {
                        ::CoTaskMemFree(Value);
                    }
                } folder;
                const auto located = ::GetAppContainerFolderPath(sidText.Value, &folder.Value);
                if (FAILED(located) || !folder.Value)
                    return WindowsLpacRefuse(Preparation, denied);
                const auto attributes = ::GetFileAttributesW(folder.Value);
                if (attributes == INVALID_FILE_ATTRIBUTES ||
                    !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
                    (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
                    return WindowsLpacRefuse(Preparation, denied);

                std::array<wchar_t, 260> windows{};
                const auto windowsSize =
                    ::GetWindowsDirectoryW(windows.data(), static_cast<UINT>(windows.size()));
                if (!windowsSize || windowsSize >= windows.size())
                    return WindowsLpacRefuse(Preparation, denied);
                std::wstring environment;
                const auto addEnvironment = [&](const wchar_t* key, const wchar_t* value)
                {
                    environment.append(key).append(L"=").append(value);
                    environment.push_back(L'\0');
                };
                addEnvironment(L"LOCALAPPDATA", folder.Value);
                addEnvironment(L"SystemRoot", windows.data());
                addEnvironment(L"TEMP", folder.Value);
                addEnvironment(L"TMP", folder.Value);
                if (mediated)
                {
                    const auto channel =
                        std::to_wstring(reinterpret_cast<std::uintptr_t>(inherited.Value));
                    addEnvironment(L"UE_RESOURCE_CHANNEL", channel.c_str());
                }
                addEnvironment(L"USERPROFILE", folder.Value);
                addEnvironment(L"WINDIR", windows.data());
                environment.push_back(L'\0');
                const auto separator = request.Executable.find_last_of(L'\\');
                const auto directory = request.Executable.substr(0, separator + 1);
                auto command = L"\"" + request.Executable + L"\"";

                auto job = WindowsJob::Create(
                    {request.JobCommitBytes, request.JobUserTimeMilliseconds, 1});
                if (!job)
                    return WindowsLpacRefuse(Preparation, job.error());

                SIZE_T size = 0;
                const DWORD attributeCount = mediated ? 5U : 4U;
                (void)::InitializeProcThreadAttributeList(nullptr, attributeCount, 0, &size);
                if (!size)
                    return WindowsLpacRefuse(Preparation, WindowsLpacNativeError());
                std::vector<std::max_align_t> storage((size + sizeof(std::max_align_t) - 1) /
                                                      sizeof(std::max_align_t));
                auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
                if (!::InitializeProcThreadAttributeList(list, attributeCount, 0, &size))
                    return WindowsLpacRefuse(Preparation, WindowsLpacNativeError());
                struct Attributes
                {
                    LPPROC_THREAD_ATTRIBUTE_LIST Value;
                    ~Attributes()
                    {
                        ::DeleteProcThreadAttributeList(Value);
                    }
                } attributesOwner{list};
                SECURITY_CAPABILITIES capabilities{};
                capabilities.AppContainerSid = package.Value;
                DWORD lpac = PROCESS_CREATION_ALL_APPLICATION_PACKAGES_OPT_OUT;
                DWORD children = PROCESS_CREATION_CHILD_PROCESS_RESTRICTED;
                HANDLE nativeJob = job->Handle_;
                const auto attribute = [&](DWORD_PTR key, void* value, SIZE_T length)
                {
                    return ::UpdateProcThreadAttribute(list, 0, key, value, length, nullptr,
                                                       nullptr) != FALSE;
                };
                if (!attribute(PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES, &capabilities,
                               sizeof(capabilities)) ||
                    !attribute(PROC_THREAD_ATTRIBUTE_ALL_APPLICATION_PACKAGES_POLICY, &lpac,
                               sizeof(lpac)) ||
                    !attribute(PROC_THREAD_ATTRIBUTE_JOB_LIST, &nativeJob, sizeof(nativeJob)) ||
                    !attribute(PROC_THREAD_ATTRIBUTE_CHILD_PROCESS_POLICY, &children,
                               sizeof(children)) ||
                    (mediated && !attribute(PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &inherited.Value,
                                            sizeof(inherited.Value))))
                    return WindowsLpacRefuse(Preparation, WindowsLpacNativeError());
                STARTUPINFOEXW startup{};
                startup.StartupInfo.cb = static_cast<DWORD>(sizeof(startup));
                startup.lpAttributeList = list;
                PROCESS_INFORMATION information{};
                constexpr DWORD flags = CREATE_SUSPENDED | CREATE_NO_WINDOW |
                                        CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT;
                WindowsLpacHandle source;
                const char* sourceCheck = nullptr;
                const auto prepared = PrepareWindowsLpacSource(source.Value, &sourceCheck);
                if (!prepared)
                    return WindowsLpacRefuse(Preparation, prepared.error(), false, {}, sourceCheck);
                if (!::CreateProcessAsUserW(source.Value, request.Executable.c_str(),
                                            command.data(), nullptr, nullptr,
                                            mediated ? TRUE : FALSE, flags, environment.data(),
                                            directory.c_str(), &startup.StartupInfo, &information))
                    return WindowsLpacRefuse(Preparation, WindowsLpacNativeError(), false, {},
                                             "source.create");

                const WindowsLpacHandle process{information.hProcess};
                const WindowsLpacHandle thread{information.hThread};
                const bool inheritedClosed = !mediated || ::CloseHandle(inherited.Value) != FALSE;
                if (mediated && inheritedClosed)
                    inherited.Value = nullptr;
                bool ran = false;
                const auto stop = [&]() noexcept -> std::error_code
                {
                    if (::WaitForSingleObject(process.Value, 0) == WAIT_OBJECT_0)
                        return {};
                    if (!::TerminateJobObject(nativeJob, 1) &&
                        !::TerminateProcess(process.Value, 1))
                    {
                        const auto error = WindowsLpacNativeError();
                        if (::WaitForSingleObject(process.Value, 0) != WAIT_OBJECT_0)
                            return error;
                        return {};
                    }
                    const auto waited = ::WaitForSingleObject(process.Value, 5000);
                    if (waited == WAIT_OBJECT_0)
                        return {};
                    if (waited == WAIT_TIMEOUT)
                        return std::make_error_code(std::errc::timed_out);
                    return WindowsLpacNativeError();
                };
                const char* check = nullptr;
                const auto fail = [&](EWindowsLpacPhase phase, std::error_code error)
                { return WindowsLpacRefuse(phase, error, ran, stop(), check); };
                const auto verify = [&]() noexcept -> TResult<void>
                {
                    check = "job.membership";
                    BOOL member = FALSE;
                    if (!::IsProcessInJob(process.Value, nativeJob, &member))
                        return std::unexpected(WindowsLpacNativeError());
                    if (!member)
                        return std::unexpected(denied);
                    check = "child.policy";
                    PROCESS_MITIGATION_CHILD_PROCESS_POLICY childPolicy{};
                    if (!::GetProcessMitigationPolicy(process.Value, ProcessChildProcessPolicy,
                                                      &childPolicy, sizeof(childPolicy)))
                        return std::unexpected(WindowsLpacNativeError());
                    if (!childPolicy.NoChildProcessCreation)
                        return std::unexpected(denied);
                    check = "job.settings";
                    const auto settings = job->VerifyState(1);
                    if (!settings)
                        return settings;
                    check = "token.open";
                    WindowsLpacHandle token;
                    if (!::OpenProcessToken(process.Value, TOKEN_QUERY | TOKEN_DUPLICATE,
                                            &token.Value))
                        return std::unexpected(WindowsLpacNativeError());
                    const auto tokenCheck =
                        VerifyWindowsLpacToken(token.Value, package.Value, &check);
                    if (!tokenCheck)
                        return tokenCheck;
                    check = "image.hash";
                    const auto currentHash = HashWindowsImage(pinned.Value);
                    if (!currentHash)
                        return std::unexpected(currentHash.error());
                    if (*currentHash != request.ArtifactSha256)
                        return std::unexpected(denied);
                    check = "image.identity";
                    const auto imageCheck =
                        VerifyWindowsProcessImage(process.Value, pinned.Value, request.Executable);
                    if (imageCheck)
                        check = nullptr;
                    return imageCheck;
                };

                if (!inheritedClosed)
                {
                    check = "mediation.close";
                    return fail(Preparation, WindowsLpacNativeError());
                }
                const auto verified = verify();
                if (!verified)
                    return fail(Verification, verified.error());
                if (!WindowsLpacAuthorized(request, policy, FinalAuthority))
                    return fail(FinalAuthority, denied);
                const auto final = verify();
                if (!final)
                    return fail(FinalVerification, final.error());

                if (mediated &&
                    execution::IsExpired(mediation->Deadline, execution::MonotonicClock::now()))
                {
                    check = "mediation.deadline";
                    return fail(FinalVerification, std::make_error_code(std::errc::timed_out));
                }
                // No user callback or path reopening between final check and resume.
                const auto previous = ::ResumeThread(thread.Value);
                if (previous != 1)
                {
                    ran = previous == 0;
                    const auto error =
                        previous == static_cast<DWORD>(-1) ? WindowsLpacNativeError() : denied;
                    return fail(Start, error);
                }
                ran = true;
                if (mediated)
                {
                    const auto served = mediation->Serve(mediation->Context);
                    if (!served)
                    {
                        check = "mediation.read";
                        return fail(Wait, served.error());
                    }
                }
                const auto waitMilliseconds = [&]() noexcept -> DWORD
                {
                    if (!mediated)
                        return request.SupervisionMilliseconds;
                    const auto remaining =
                        std::chrono::ceil<std::chrono::milliseconds>(
                            mediation->Deadline - execution::MonotonicClock::now())
                            .count();
                    return remaining <= 0 ? 0U : static_cast<DWORD>(remaining);
                }();
                const auto waited = ::WaitForSingleObject(process.Value, waitMilliseconds);
                const bool expired = waited == WAIT_TIMEOUT;
                if (expired)
                {
                    const auto cleanup = stop();
                    if (cleanup)
                        return WindowsLpacRefuse(Cleanup, cleanup, true, cleanup);
                }
                else if (waited != WAIT_OBJECT_0)
                    return fail(Wait, WindowsLpacNativeError());

                DWORD code = 0;
                if (!::GetExitCodeProcess(process.Value, &code))
                    return fail(Wait, WindowsLpacNativeError());
                return SWindowsLpacReceipt{code, expired};
            }
        };
#endif
    } // namespace detail

    // Synchronous supervised execution. Host provisioning and serialization
    // are explicit preconditions. No strict-profile conversion, stale permit,
    // inherited caller handles or unsupervised process owner is exposed.
    [[nodiscard]] inline std::expected<SWindowsLpacReceipt, SWindowsLpacFailure>
    RunWindowsLpac(SWindowsLpacRequest request, SWindowsLpacPolicy policy) noexcept
    {
        using enum EWindowsLpacPhase;
        if (!SameVersion(request.Version, WindowsLpacProfileV1))
            return detail::WindowsLpacRefuse(Request,
                                             std::make_error_code(std::errc::not_supported));
        if (!detail::ValidWindowsLpacRequest(request))
            return detail::WindowsLpacRefuse(Request,
                                             std::make_error_code(std::errc::invalid_argument));
        if (!detail::WindowsLpacAuthorized(request, policy, InitialAuthority))
            return detail::WindowsLpacRefuse(InitialAuthority,
                                             std::make_error_code(std::errc::permission_denied));
#if defined(_WIN32)
        try
        {
            return detail::WindowsLpacRunner::Run(request, policy);
        }
        catch (const std::bad_alloc&)
        {
            return detail::WindowsLpacRefuse(Preparation,
                                             std::make_error_code(std::errc::not_enough_memory));
        }
        catch (...)
        {
            return detail::WindowsLpacRefuse(Preparation,
                                             std::make_error_code(std::errc::io_error));
        }
#else
        return detail::WindowsLpacRefuse(Preparation,
                                         std::make_error_code(std::errc::not_supported));
#endif
    }
} // namespace ue::isolation
