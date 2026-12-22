#pragma once

#include <ue/foundation/Result.hpp>

#include <cstdint>
#include <limits>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace ue::isolation::detail
{
    // Native job semantics, not an implementation of SResourceLimits.
    struct SWindowsJobLimits
    {
        std::uint64_t CommitBytes = 0;
        std::uint64_t UserTimeMilliseconds = 0;
        std::uint32_t ActiveProcesses = 0;
    };

    [[nodiscard]] constexpr bool ValidWindowsJobLimits(SWindowsJobLimits limits) noexcept
    {
        constexpr auto MaximumTime = std::numeric_limits<std::int64_t>::max() / 10000;
        constexpr auto MaximumBytes = std::numeric_limits<std::uintptr_t>::max();
        return limits.CommitBytes != 0 && limits.CommitBytes <= MaximumBytes &&
               limits.UserTimeMilliseconds != 0 &&
               limits.UserTimeMilliseconds <= static_cast<std::uint64_t>(MaximumTime) &&
               limits.ActiveProcesses != 0;
    }

#if defined(_WIN32)
    // Own an unnamed native job. The native runner alone may attach the
    // prepared process at creation; no public handle export.
    class WindowsJob final
    {
    public:
        WindowsJob(const WindowsJob&) = delete;
        WindowsJob& operator=(const WindowsJob&) = delete;
        WindowsJob& operator=(WindowsJob&&) = delete;

        WindowsJob(WindowsJob&& other) noexcept
            : Handle_(std::exchange(other.Handle_, nullptr)), Limits_(other.Limits_)
        {
        }

        ~WindowsJob()
        {
            if (Handle_)
                ::CloseHandle(Handle_);
        }

        [[nodiscard]] static TResult<WindowsJob> Create(SWindowsJobLimits limits) noexcept
        {
            if (!ValidWindowsJobLimits(limits))
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));

            const auto handle = ::CreateJobObjectW(nullptr, nullptr);
            if (!handle)
                return std::unexpected(NativeError());

            WindowsJob job{handle, limits};
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION information{};
            information.BasicLimitInformation.LimitFlags = RequiredFlags;
            information.BasicLimitInformation.ActiveProcessLimit = limits.ActiveProcesses;
            information.BasicLimitInformation.PerJobUserTimeLimit.QuadPart =
                static_cast<LONGLONG>(limits.UserTimeMilliseconds * 10000);
            information.JobMemoryLimit = static_cast<SIZE_T>(limits.CommitBytes);
            if (!::SetInformationJobObject(handle, JobObjectExtendedLimitInformation, &information,
                                           static_cast<DWORD>(sizeof(information))))
                return std::unexpected(NativeError());

            JOBOBJECT_END_OF_JOB_TIME_INFORMATION end{};
            end.EndOfJobTimeAction = JOB_OBJECT_TERMINATE_AT_END_OF_JOB;
            if (!::SetInformationJobObject(handle, JobObjectEndOfJobTimeInformation, &end,
                                           static_cast<DWORD>(sizeof(end))))
                return std::unexpected(NativeError());

            const auto verified = job.Verify();
            if (!verified)
                return std::unexpected(verified.error());
            return job;
        }

        // Query the actual object. Success is evidence only for the native
        // settings of this empty job, not for protection of any subject.
        [[nodiscard]] TResult<void> Verify() const noexcept
        {
            return VerifyState(0);
        }

    private:
        friend struct WindowsLpacRunner;

        [[nodiscard]] TResult<void> VerifyState(DWORD processes) const noexcept
        {
            if (!Handle_)
                return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));

            JOBOBJECT_EXTENDED_LIMIT_INFORMATION information{};
            if (!::QueryInformationJobObject(Handle_, JobObjectExtendedLimitInformation,
                                             &information, static_cast<DWORD>(sizeof(information)),
                                             nullptr))
                return std::unexpected(NativeError());

            JOBOBJECT_END_OF_JOB_TIME_INFORMATION end{};
            if (!::QueryInformationJobObject(Handle_, JobObjectEndOfJobTimeInformation, &end,
                                             static_cast<DWORD>(sizeof(end)), nullptr))
                return std::unexpected(NativeError());

            DWORD handleFlags = 0;
            if (!::GetHandleInformation(Handle_, &handleFlags))
                return std::unexpected(NativeError());

            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
            if (!::QueryInformationJobObject(Handle_, JobObjectBasicAccountingInformation,
                                             &accounting, static_cast<DWORD>(sizeof(accounting)),
                                             nullptr))
                return std::unexpected(NativeError());

            if ((handleFlags & HANDLE_FLAG_INHERIT) ||
                accounting.TotalProcesses != processes || accounting.ActiveProcesses != processes)
                return std::unexpected(std::make_error_code(std::errc::state_not_recoverable));

            const auto& basic = information.BasicLimitInformation;
            if (basic.LimitFlags != RequiredFlags ||
                basic.ActiveProcessLimit != Limits_.ActiveProcesses ||
                basic.PerJobUserTimeLimit.QuadPart !=
                    static_cast<LONGLONG>(Limits_.UserTimeMilliseconds * 10000) ||
                information.JobMemoryLimit != static_cast<SIZE_T>(Limits_.CommitBytes) ||
                end.EndOfJobTimeAction != JOB_OBJECT_TERMINATE_AT_END_OF_JOB)
                return std::unexpected(std::make_error_code(std::errc::state_not_recoverable));
            return {};
        }

        static constexpr DWORD RequiredFlags = JOB_OBJECT_LIMIT_ACTIVE_PROCESS |
                                               JOB_OBJECT_LIMIT_JOB_MEMORY |
                                               JOB_OBJECT_LIMIT_JOB_TIME |
                                               JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

        WindowsJob(HANDLE handle, SWindowsJobLimits limits) noexcept
            : Handle_(handle), Limits_(limits)
        {
        }

        static std::error_code NativeError() noexcept
        {
            return {static_cast<int>(::GetLastError()), std::system_category()};
        }

        HANDLE Handle_ = nullptr;
        SWindowsJobLimits Limits_;
    };
#endif
} // namespace ue::isolation::detail
