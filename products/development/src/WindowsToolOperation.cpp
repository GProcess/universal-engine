#include "WindowsToolOperation.hpp"

#if defined(_WIN32)
#include <ue/process/ExternalProcess.hpp>

#include <cassert>

namespace ue::development::detail
{
    namespace
    {
        std::error_code NativeError() noexcept
        {
            return {static_cast<int>(::GetLastError()), std::system_category()};
        }

        std::error_code Invalid() noexcept
        {
            return std::make_error_code(std::errc::invalid_argument);
        }

        void Remember(std::error_code& destination, std::error_code error) noexcept
        {
            if (!destination && error)
                destination = error;
        }

        // Explicit inherited handle list only. Parent readers are not
        // inheritable; the parent's stdin writer is closed before creation.
        TResult<void> Pipe(WindowsToolHandle& read, WindowsToolHandle& write,
                           bool parentReads) noexcept
        {
            SECURITY_ATTRIBUTES security{static_cast<DWORD>(sizeof(security)), nullptr, TRUE};
            HANDLE reader = nullptr;
            HANDLE writer = nullptr;
            if (!::CreatePipe(&reader, &writer, &security, 0))
                return std::unexpected(NativeError());
            read.Adopt(reader);
            write.Adopt(writer);
            if (!::SetHandleInformation(parentReads ? reader : writer, HANDLE_FLAG_INHERIT, 0))
                return std::unexpected(NativeError());
            return {};
        }

        class AttributeList final
        {
        public:
            AttributeList() = default;
            AttributeList(const AttributeList&) = delete;
            AttributeList& operator=(const AttributeList&) = delete;
            ~AttributeList()
            {
                if (List_)
                    ::DeleteProcThreadAttributeList(List_);
            }
            TResult<void> Open()
            {
                SIZE_T size = 0;
                (void)::InitializeProcThreadAttributeList(nullptr, 2, 0, &size);
                if (size == 0)
                    return std::unexpected(NativeError());
                Storage_.resize((size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
                auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(Storage_.data());
                if (!::InitializeProcThreadAttributeList(list, 2, 0, &size))
                    return std::unexpected(NativeError());
                List_ = list;
                return {};
            }
            LPPROC_THREAD_ATTRIBUTE_LIST Get() const noexcept
            {
                return List_;
            }

        private:
            std::vector<std::max_align_t> Storage_;
            LPPROC_THREAD_ATTRIBUTE_LIST List_ = nullptr;
        };

        // Reuse the current core's private, tested CRT quoting and UTF-8
        // conversion without changing its direct-child launch contract.
        TResult<void> Inputs(const SToolRequest& request, std::wstring& command,
                             std::wstring& environment)
        {
            command = L"\"" + request.Tool.Executable.native() + L"\"";
            for (const auto& argument : request.Arguments)
                process::detail::AppendArgument(command, process::detail::Wide(argument));
            if (command.size() >= 32767)
                return std::unexpected(Invalid());
            std::vector<const SToolEnvironmentEntry*> entries;
            for (const auto& entry : request.Environment)
                entries.push_back(&entry);
            std::sort(entries.begin(), entries.end(), [](const auto* a, const auto* b)
                      { return process::detail::NameLess(a->Name, b->Name); });
            for (const auto* entry : entries)
            {
                environment += process::detail::Wide(entry->Name);
                environment += L'=';
                environment += process::detail::Wide(entry->Value);
                environment += L'\0';
            }
            if (environment.empty())
                environment += L'\0';
            environment += L'\0';
            if (environment.size() > 32767)
                return std::unexpected(Invalid());
            return {};
        }
    } // namespace

    WindowsToolHandle::~WindowsToolHandle()
    {
        (void)Close();
    }

    void WindowsToolHandle::Adopt(HANDLE value) noexcept
    {
        assert(!Valid());
        Value_ = value;
    }

    std::error_code WindowsToolHandle::Close() noexcept
    {
        if (!Valid())
            return {};
        if (!::CloseHandle(Value_))
            return NativeError();
        Value_ = nullptr;
        return {};
    }

    WindowsToolState::WindowsToolState(WindowsToolJob job, const SToolRequest& request)
        : Job_(std::move(job)), Stdout_(request.Stdout), Stderr_(request.Stderr),
          Deadline_(request.Deadline), CleanupWait_(request.CleanupWait)
    {
    }

    bool WindowsToolState::CanRelease() const noexcept
    {
        return ToolCollected(Created_, RootExited_, TreeEmpty(), Stdout_.Resolved(),
                             Stderr_.Resolved(), !Thread_.Valid());
    }

    void WindowsToolState::OnAbandon() noexcept
    {
        if (!CanRelease())
            Stop(EWindowsToolStop::Abandoned);
    }

    void WindowsToolState::RequestStop() noexcept
    {
        if (!CanRelease())
            Stop(EWindowsToolStop::Requested);
    }

    void WindowsToolState::Stop(EWindowsToolStop cause) noexcept
    {
        if (!Created_ || CanRelease())
            return;
        if (Stop_ == EWindowsToolStop::None)
        {
            Stop_ = cause;
            const auto now = execution::MonotonicClock::now();
            const auto deadline = execution::MakeDeadline(now, CleanupWait_);
            CleanupDeadline_ = deadline ? *deadline : now;
        }
        const auto stopped = Job_.Terminate();
        if (!stopped)
            Remember(StopError_, stopped.error());
        // If membership could not be established, the root is still suspended
        // and must also be explicitly terminated by its owned process handle.
        if (!VerifiedMember_ && !RootExited_)
        {
            const auto wait = ::WaitForSingleObject(Root_.Get(), 0);
            if (wait == WAIT_FAILED)
                Remember(StopError_, NativeError());
            else if (wait == WAIT_TIMEOUT && !::TerminateProcess(Root_.Get(), 1))
                Remember(StopError_, NativeError());
        }
    }

    void WindowsToolState::FailObservation(std::error_code error) noexcept
    {
        Remember(ObservationError_, error);
        if (Stop_ == EWindowsToolStop::None)
            Stop(EWindowsToolStop::Failure);
    }

    void WindowsToolState::ResolveIncomplete(SWindowsToolStream& stream) noexcept
    {
        if (!stream.Eof)
            stream.Incomplete = true;
        const auto closed = stream.Reader.Close();
        if (closed)
            FailObservation(closed);
    }

    void WindowsToolState::Drain(SWindowsToolStream& stream) noexcept
    {
        if (stream.Resolved())
            return;
        if (stream.Eof || stream.Incomplete)
        {
            ResolveIncomplete(stream);
            return;
        }
        // Serialized sole reader; read no more than the bytes PeekNamedPipe
        // reports. One bounded chunk per stream per poll gives fair draining.
        DWORD available = 0;
        if (!::PeekNamedPipe(stream.Reader.Get(), nullptr, 0, nullptr, &available, nullptr))
        {
            const DWORD error = ::GetLastError();
            if (error == ERROR_BROKEN_PIPE)
                stream.Eof = true;
            else
                FailObservation({static_cast<int>(error), std::system_category()});
            ResolveIncomplete(stream);
            return;
        }
        if (available == 0)
            return;
        std::array<std::byte, 4096> buffer{};
        const DWORD amount = std::min(available, static_cast<DWORD>(buffer.size()));
        DWORD read = 0;
        if (!::ReadFile(stream.Reader.Get(), buffer.data(), amount, &read, nullptr))
        {
            const DWORD error = ::GetLastError();
            if (error == ERROR_BROKEN_PIPE)
                stream.Eof = true;
            else
                FailObservation({static_cast<int>(error), std::system_category()});
            ResolveIncomplete(stream);
            return;
        }
        if (read == 0 || read > amount)
        {
            FailObservation(std::make_error_code(std::errc::io_error));
            ResolveIncomplete(stream);
            return;
        }
        const auto result = stream.Capture.Observe(std::span{buffer}.first(read));
        if (result == EOutputObservation::Exceeded && Stop_ == EWindowsToolStop::None)
            Stop(EWindowsToolStop::OutputLimit);
        else if (result == EOutputObservation::Invalid)
        {
            FailObservation(Invalid());
            ResolveIncomplete(stream);
        }
    }

    void WindowsToolState::ObserveRoot() noexcept
    {
        if (RootExited_)
            return;
        const auto wait = ::WaitForSingleObject(Root_.Get(), 0);
        if (wait == WAIT_FAILED)
            FailObservation(NativeError());
        else if (wait == WAIT_OBJECT_0)
        {
            DWORD code = 0;
            if (!::GetExitCodeProcess(Root_.Get(), &code))
                FailObservation(NativeError());
            else
            {
                Exit_ = static_cast<std::uint32_t>(code);
                RootExited_ = true;
            }
        }
        else if (wait != WAIT_TIMEOUT)
            FailObservation(std::make_error_code(std::errc::state_not_recoverable));
    }

    void WindowsToolState::ObserveTree() noexcept
    {
        const auto count = Job_.ActiveProcesses();
        Tree_.Update(count.transform([](std::uint32_t active) { return active == 0; }));
        if (!count)
            FailObservation(count.error());
    }

    void WindowsToolState::Poll() noexcept
    {
        if (CanRelease())
            return;
        if (Stop_ == EWindowsToolStop::None &&
            execution::IsExpired(Deadline_, execution::MonotonicClock::now()))
            Stop(EWindowsToolStop::Deadline);
        const auto threadClosed = Thread_.Close();
        if (threadClosed)
            FailObservation(threadClosed);
        Drain(Stdout_);
        Drain(Stderr_);
        ObserveRoot();
        ObserveTree();
        if (!CanRelease() &&
            execution::IsExpired(CleanupDeadline_, execution::MonotonicClock::now()))
        {
            CleanupExpired_ = true;
            // Do not discard tree ownership on timeout. Once all processes
            // are known gone, unresolved capture can be explicitly incomplete.
            if (RootExited_ && TreeEmpty())
            {
                ResolveIncomplete(Stdout_);
                ResolveIncomplete(Stderr_);
            }
        }
    }

    TResult<bool> WindowsToolState::WaitUntil(execution::Deadline waitDeadline) noexcept
    {
        if (waitDeadline == execution::Deadline::max())
            return std::unexpected(Invalid());
        for (;;)
        {
            Poll();
            if (CanRelease())
                return true;
            if (CleanupExpired_ ||
                execution::IsExpired(waitDeadline, execution::MonotonicClock::now()))
                return false;
            ::Sleep(1);
        }
    }

    void WindowsToolState::Create(const SToolRequest& request, std::wstring& command,
                                  std::wstring& environment, STARTUPINFOEXW& startup,
                                  WindowsToolHandle& input, WindowsToolHandle& out,
                                  WindowsToolHandle& err) noexcept
    {
        PROCESS_INFORMATION information{};
        if (!::CreateProcessW(request.Tool.Executable.c_str(), command.data(), nullptr, nullptr,
                              TRUE,
                              EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED |
                                  CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW,
                              environment.data(), request.WorkingDirectory.c_str(),
                              &startup.StartupInfo, &information))
        {
            LaunchError_ = NativeError();
            return;
        }
        Created_ = true;
        Root_.Adopt(information.hProcess);
        Thread_.Adopt(information.hThread);
        // All postcreation state and ownership were provisioned beforehand.
        Remember(LaunchError_, input.Close());
        Remember(LaunchError_, out.Close());
        Remember(LaunchError_, err.Close());
        const auto membership = Job_.VerifyInitialProcess(Root_.Get());
        VerifiedMember_ = membership.has_value();
        if (!membership)
            Remember(LaunchError_, membership.error());
        if (execution::IsExpired(Deadline_, execution::MonotonicClock::now()))
            Remember(LaunchError_, std::make_error_code(std::errc::timed_out));
        if (LaunchError_)
        {
            Stop(EWindowsToolStop::Failure);
            return;
        }
        // Conservatively record potential effects before the resume attempt.
        MayHaveRun_ = true;
        const DWORD previous = ::ResumeThread(Thread_.Get());
        if (previous != 1)
        {
            LaunchError_ = previous == static_cast<DWORD>(-1)
                               ? NativeError()
                               : std::make_error_code(std::errc::state_not_recoverable);
            Stop(EWindowsToolStop::Failure);
        }
        const auto closed = Thread_.Close();
        if (closed)
            FailObservation(closed);
    }

    TResult<WindowsToolRecovery::Lease> StartWindowsTool(PreparedToolRequest prepared,
                                                         const Workspace& workspace,
                                                         SNativeToolPolicy policy,
                                                         WindowsToolRecovery& recovery) noexcept
    {
        try
        {
            const auto* request = prepared.View();
            if (!request)
                return std::unexpected(Invalid());
            if (recovery.Occupied())
                return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
            std::wstring command;
            std::wstring environment;
            const auto inputs = Inputs(*request, command, environment);
            if (!inputs)
                return std::unexpected(inputs.error());
            auto job = WindowsToolJob::Create(request->ProcessLimit);
            if (!job)
                return std::unexpected(job.error());
            auto owner = std::make_unique<WindowsToolState>(std::move(*job), *request);
            auto lease = recovery.Reserve(std::move(owner));
            if (!lease)
                return std::unexpected(lease.error());
            auto& state = *lease->Get();
            WindowsToolHandle input;
            WindowsToolHandle inputWriter;
            WindowsToolHandle out;
            WindowsToolHandle err;
            auto pipes = Pipe(input, inputWriter, false);
            if (!pipes)
                return std::unexpected(pipes.error());
            if (const auto closed = inputWriter.Close())
                return std::unexpected(closed);
            pipes = Pipe(state.StdoutReader(), out, true);
            if (!pipes)
                return std::unexpected(pipes.error());
            pipes = Pipe(state.StderrReader(), err, true);
            if (!pipes)
                return std::unexpected(pipes.error());
            std::array inherited{input.Get(), out.Get(), err.Get()};
            AttributeList attributes;
            const auto opened = attributes.Open();
            if (!opened)
                return std::unexpected(opened.error());
            if (!::UpdateProcThreadAttribute(attributes.Get(), 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                             inherited.data(), sizeof(inherited), nullptr, nullptr))
                return std::unexpected(NativeError());
            const auto bound = state.Job().BindCreation(attributes.Get());
            if (!bound)
                return std::unexpected(bound.error());
            STARTUPINFOEXW startup{};
            startup.StartupInfo.cb = static_cast<DWORD>(sizeof(startup));
            startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
            startup.StartupInfo.hStdInput = input.Get();
            startup.StartupInfo.hStdOutput = out.Get();
            startup.StartupInfo.hStdError = err.Get();
            startup.lpAttributeList = attributes.Get();

            const auto admitted = ConsumeNativeTool(std::move(prepared), workspace, policy);
            if (!admitted)
                return std::unexpected(admitted.error());
            state.Create(**admitted, command, environment, startup, input, out, err);
            if (!state.Created())
                return std::unexpected(state.LaunchError());
            return std::move(*lease);
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (const std::system_error& error)
        {
            return std::unexpected(error.code());
        }
        catch (const std::length_error&)
        {
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }
    }
} // namespace ue::development::detail
#endif
