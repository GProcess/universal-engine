#pragma once

#include <ue/foundation/Result.hpp>

#include <cstdint>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace ue::development::detail
{
    // Private job for trusted Development tools, not a sandbox. Never export,
    // duplicate or inherit the job handle. The host must prevent other code
    // from obtaining job handles and keep the admitted namespace stable.
    class WindowsToolJob final
    {
    public:
        WindowsToolJob(const WindowsToolJob&) = delete;
        WindowsToolJob& operator=(const WindowsToolJob&) = delete;
        WindowsToolJob& operator=(WindowsToolJob&&) = delete;
        WindowsToolJob(WindowsToolJob&& other) noexcept
            : Handle_(std::exchange(other.Handle_, nullptr)), Limit_(other.Limit_)
        {
        }
        ~WindowsToolJob()
        {
            if (Handle_)
                ::CloseHandle(Handle_);
        }

        [[nodiscard]] static TResult<WindowsToolJob> Create(std::uint32_t limit) noexcept
        {
            if (limit == 0)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));

            const HANDLE handle = ::CreateJobObjectW(nullptr, nullptr);
            if (!handle)
                return std::unexpected(NativeError());

            WindowsToolJob job{handle, limit};
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION information{};
            information.BasicLimitInformation.LimitFlags = RequiredFlags;
            information.BasicLimitInformation.ActiveProcessLimit = limit;
            if (!::SetInformationJobObject(handle, JobObjectExtendedLimitInformation, &information,
                                           static_cast<DWORD>(sizeof(information))))
                return std::unexpected(NativeError());

            const auto checked = job.VerifyEmptyBeforeCreation();
            if (!checked)
                return std::unexpected(checked.error());
            return job;
        }

        [[nodiscard]] TResult<void> VerifyLimits() const noexcept
        {
            if (!Handle_)
                return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
            DWORD flags = 0;
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION information{};
            if (!::GetHandleInformation(Handle_, &flags) ||
                !::QueryInformationJobObject(Handle_, JobObjectExtendedLimitInformation,
                                             &information, static_cast<DWORD>(sizeof(information)),
                                             nullptr))
                return std::unexpected(NativeError());
            if ((flags & HANDLE_FLAG_INHERIT) ||
                information.BasicLimitInformation.LimitFlags != RequiredFlags ||
                information.BasicLimitInformation.ActiveProcessLimit != Limit_)
                return std::unexpected(Unverified());
            return {};
        }

        [[nodiscard]] TResult<void> VerifyEmptyBeforeCreation() const noexcept
        {
            const auto limits = VerifyLimits();
            if (!limits)
                return std::unexpected(limits.error());
            const auto accounting = Accounting();
            if (!accounting)
                return std::unexpected(accounting.error());
            if (accounting->TotalProcesses != 0 || accounting->ActiveProcesses != 0)
                return std::unexpected(Unverified());
            return {};
        }

        // The attribute list borrows the handle value at this stable address.
        // Do not move or destroy this owner until the list is deleted.
        // Creation must use EXTENDED_STARTUPINFO_PRESENT and CREATE_SUSPENDED,
        // never CREATE_BREAKAWAY_FROM_JOB. No late assignment fallback.
        [[nodiscard]] TResult<void> BindCreation(LPPROC_THREAD_ATTRIBUTE_LIST list) & noexcept
        {
            if (!list)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const auto verified = VerifyEmptyBeforeCreation();
            if (!verified)
                return std::unexpected(verified.error());
            if (!::UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &Handle_,
                                             sizeof(Handle_), nullptr, nullptr))
                return std::unexpected(NativeError());
            return {};
        }

        // Use the actual suspended process handle returned by CreateProcessW.
        // This verifies membership and job state, not the thread suspend count.
        [[nodiscard]] TResult<void> VerifyInitialProcess(HANDLE process) const noexcept
        {
            if (!process || process == INVALID_HANDLE_VALUE)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const auto limits = VerifyLimits();
            if (!limits)
                return std::unexpected(limits.error());
            BOOL member = FALSE;
            if (!::IsProcessInJob(process, Handle_, &member))
                return std::unexpected(NativeError());
            if (!member)
                return std::unexpected(Unverified());
            const auto wait = ::WaitForSingleObject(process, 0);
            if (wait == WAIT_FAILED)
                return std::unexpected(NativeError());
            if (wait != WAIT_TIMEOUT)
                return std::unexpected(Unverified());
            const auto accounting = Accounting();
            if (!accounting)
                return std::unexpected(accounting.error());
            if (accounting->TotalProcesses != 1 || accounting->ActiveProcesses != 1)
                return std::unexpected(Unverified());
            return {};
        }

        [[nodiscard]] TResult<std::uint32_t> ActiveProcesses() const noexcept
        {
            const auto accounting = Accounting();
            if (!accounting)
                return std::unexpected(accounting.error());
            return static_cast<std::uint32_t>(accounting->ActiveProcesses);
        }

        // A successful termination request is NOT proof of tree emptiness.
        // Keep ownership and independently observe collection before release.
        [[nodiscard]] TResult<void> Terminate() noexcept
        {
            if (!Handle_)
                return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
            if (!::TerminateJobObject(Handle_, 1))
                return std::unexpected(NativeError());
            return {};
        }

    private:
        static constexpr DWORD RequiredFlags =
            JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

        WindowsToolJob(HANDLE handle, std::uint32_t limit) noexcept
            : Handle_(handle), Limit_(limit)
        {
        }

        [[nodiscard]] TResult<JOBOBJECT_BASIC_ACCOUNTING_INFORMATION> Accounting() const noexcept
        {
            if (!Handle_)
                return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
            if (!::QueryInformationJobObject(Handle_, JobObjectBasicAccountingInformation,
                                             &accounting, static_cast<DWORD>(sizeof(accounting)),
                                             nullptr))
                return std::unexpected(NativeError());
            return accounting;
        }

        [[nodiscard]] static std::error_code NativeError() noexcept
        {
            return {static_cast<int>(::GetLastError()), std::system_category()};
        }
        [[nodiscard]] static std::error_code Unverified() noexcept
        {
            return std::make_error_code(std::errc::state_not_recoverable);
        }

        HANDLE Handle_ = nullptr;
        std::uint32_t Limit_ = 0;
    };
} // namespace ue::development::detail
#endif
