#include "CheckpointRecord.hpp"

#include "Foreground.hpp"

#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <string_view>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ue::host
{
    namespace
    {
        using checkpoint::Record;
        using Boundary = ECheckpointBoundary;
        using Path = std::filesystem::path;

#ifdef _WIN32
        using Handle = HANDLE;
        const Handle Invalid = INVALID_HANDLE_VALUE;
        bool Close(Handle handle)
        {
            return CloseHandle(handle) != FALSE;
        }
#else
        using Handle = int;
        constexpr Handle Invalid = -1;
        bool Close(Handle handle)
        {
            return close(handle) == 0;
        }
#endif
        struct File final
        {
            Handle Value;
            explicit File(Handle handle = Invalid) : Value(handle)
            {
            }
            File(const File&) = delete;
            File& operator=(const File&) = delete;
            ~File()
            {
                if (Value != Invalid)
                    static_cast<void>(Close(Value));
            }
            bool Finish()
            {
                return Close(std::exchange(Value, Invalid));
            }
        };

        // A private local directory with stable trusted ancestors is required.
        // The lock must stay independent of the file replaced during an update.
#ifdef _WIN32
        Handle Lock(const Path& directory, bool initialize)
        {
            const std::wstring_view name{directory.native()};
            if (name.size() < 4 || name[1] != L':' || name.find(L':', 2) != name.npos ||
                name.find(L'\0') != name.npos)
                return Invalid;
            const wchar_t root[]{name[0], L':', L'\\', L'\0'};
            if (GetDriveTypeW(root) != DRIVE_FIXED)
                return Invalid;

            Path current{root};
            for (const auto& part : directory.relative_path())
            {
                if (part.empty() || part.native().back() == L'.' || part.native().back() == L' ')
                    return Invalid;
                current /= part;
                const auto attributes = GetFileAttributesW(current.c_str());
                if (attributes == INVALID_FILE_ATTRIBUTES ||
                    (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) !=
                        FILE_ATTRIBUTE_DIRECTORY)
                    return Invalid;
            }

            // Do not deny the system access to the parent directory during
            // replacement. Only initialization may provision the empty lock.
            current /= L"progress.lock";
            File lock{CreateFileW(current.c_str(), GENERIC_READ, 0, nullptr,
                                  initialize ? OPEN_ALWAYS : OPEN_EXISTING,
                                  FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
            BY_HANDLE_FILE_INFORMATION info{};
            if (lock.Value == Invalid || GetFileType(lock.Value) != FILE_TYPE_DISK ||
                !GetFileInformationByHandle(lock.Value, &info) ||
                (info.dwFileAttributes &
                 (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
                info.nNumberOfLinks != 1 || info.nFileSizeHigh != 0 || info.nFileSizeLow != 0)
                return Invalid;
            return std::exchange(lock.Value, Invalid);
        }

        struct Storage
        {
            Path State;
            Path Stage;

            explicit Storage(const Path& directory, Handle)
                : State(directory / L"progress.bin"), Stage(directory / L"progress.tmp")
            {
                State.make_preferred();
                Stage.make_preferred();
            }

            static bool Missing(const Path& path)
            {
                return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
                       GetLastError() == ERROR_FILE_NOT_FOUND;
            }
            bool Clear() const
            {
                return Missing(Stage);
            }
            bool Empty() const
            {
                return Missing(State);
            }

            bool Read(Record& bytes) const
            {
                File file{CreateFileW(State.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                      OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
                BY_HANDLE_FILE_INFORMATION info{};
                DWORD read = 0;
                return file.Value != Invalid && GetFileType(file.Value) == FILE_TYPE_DISK &&
                       GetFileInformationByHandle(file.Value, &info) &&
                       !(info.dwFileAttributes &
                         (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
                       info.nNumberOfLinks == 1 && info.nFileSizeHigh == 0 &&
                       info.nFileSizeLow == bytes.size() &&
                       ReadFile(file.Value, bytes.data(), static_cast<DWORD>(bytes.size()), &read,
                                nullptr) &&
                       read == bytes.size() && file.Finish();
            }
            Handle Create() const
            {
                return CreateFileW(Stage.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                   FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            }
            static bool Write(Handle file, const Record& bytes)
            {
                DWORD written = 0;
                return WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written,
                                 nullptr) &&
                       written == bytes.size();
            }
            static bool Flush(Handle file)
            {
                return FlushFileBuffers(file) != FALSE;
            }
            bool Replace(bool initialize) const
            {
                const DWORD flags = initialize ? MOVEFILE_WRITE_THROUGH
                                               : MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING;
                return MoveFileExW(Stage.c_str(), State.c_str(), flags) != FALSE;
            }
            // MoveFileExW above requests write-through. No POSIX directory fsync claim.
            static bool Synchronize()
            {
                return true;
            }
        };
#else
        Handle Lock(const Path& directory, bool)
        {
            if (directory.native().find('\0') != std::string::npos)
                return Invalid;
            constexpr int flags = O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW;
            File current{open("/", flags)};
            for (const auto& part : directory.relative_path())
            {
                if (current.Value == Invalid || part.empty() || part == "." || part == "..")
                    return Invalid;
                File child{openat(current.Value, part.c_str(), flags)};
                std::swap(current.Value, child.Value);
            }
            struct stat info{};
            if (current.Value == Invalid || fstat(current.Value, &info) != 0 ||
                info.st_uid != geteuid() || (info.st_mode & 0022) != 0 ||
                flock(current.Value, LOCK_EX | LOCK_NB) != 0)
                return Invalid;
            return std::exchange(current.Value, Invalid);
        }

        struct Storage
        {
            Handle Directory;
            static constexpr auto State = "progress.bin";
            static constexpr auto Stage = "progress.tmp";
            explicit Storage(const Path&, Handle directory) : Directory(directory)
            {
            }

            bool Missing(const char* name) const
            {
                struct stat info{};
                return fstatat(Directory, name, &info, AT_SYMLINK_NOFOLLOW) != 0 && errno == ENOENT;
            }
            bool Clear() const
            {
                return Missing(Stage);
            }
            bool Empty() const
            {
                return Missing(State);
            }

            bool Read(Record& bytes) const
            {
                struct stat info{};
                if (fstatat(Directory, State, &info, AT_SYMLINK_NOFOLLOW) != 0 ||
                    !S_ISREG(info.st_mode))
                    return false;
                File file{openat(Directory, State, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
                return file.Value != Invalid && fstat(file.Value, &info) == 0 &&
                       S_ISREG(info.st_mode) && info.st_nlink == 1 && info.st_uid == geteuid() &&
                       (info.st_mode & 0022) == 0 &&
                       info.st_size == static_cast<off_t>(bytes.size()) &&
                       read(file.Value, bytes.data(), bytes.size()) ==
                           static_cast<ssize_t>(bytes.size()) &&
                       file.Finish();
            }
            Handle Create() const
            {
                return openat(Directory, Stage,
                              O_WRONLY | O_CLOEXEC | O_NOFOLLOW | O_CREAT | O_EXCL, 0600);
            }
            static bool Write(Handle file, const Record& bytes)
            {
                return write(file, bytes.data(), bytes.size()) ==
                       static_cast<ssize_t>(bytes.size());
            }
            static bool Flush(Handle file)
            {
                return fsync(file) == 0;
            }
            bool Replace(bool initialize) const
            {
                return renameat2(Directory, Stage, Directory, State,
                                 initialize ? RENAME_NOREPLACE : 0) == 0;
            }
            bool Synchronize() const
            {
                return fsync(Directory) == 0;
            }
        };
#endif
    } // namespace

    TCheckpointResult RunCheckpoint(ECheckpointAction action, const Path& directory,
                                    std::uint32_t expectedGeneration,
                                    TCheckpointProbe probe) noexcept
    {
        constexpr auto refused = std::unexpected(ECheckpointError::Refused);
        constexpr auto uncertain = std::unexpected(ECheckpointError::Unconfirmed);
        bool committing = false;
        try
        {
            const auto observe = [probe](Boundary point) { return !probe || probe(point); };
            const bool initialize = action == ECheckpointAction::Initialize;
            const bool resume = action == ECheckpointAction::Resume;
            if ((!initialize && !resume && action != ECheckpointAction::Inspect) ||
                resume != (expectedGeneration != 0) || !directory.is_absolute() ||
                !directory.has_relative_path() ||
                Configuration{}.MaxContributions() != checkpoint::Contributions)
                return refused;

            const File lock{Lock(directory, initialize)};
            if (lock.Value == Invalid || !observe(Boundary::Locked))
                return refused;
            const Storage storage{directory, lock.Value};
            if (!storage.Clear())
                return refused;
            SCheckpoint state{checkpoint::Schema, 0, 1};
            if (initialize)
            {
                if (!storage.Empty())
                    return refused;
            }
            else
            {
                Record bytes{};
                if (!storage.Read(bytes))
                    return refused;
                const auto saved = checkpoint::Decode(bytes);
                if (!saved || (resume && saved->Generation != expectedGeneration))
                    return refused;
                state = *saved;
            }
            if (!observe(Boundary::Validated))
                return refused;
            if (!initialize && (!resume || state.Next == CheckCount))
                return state;

            if (resume)
            {
                ForegroundHost owner;
                if (!owner.Start())
                    return refused;
                const auto result = owner.Submit();
                if (!owner.RequestStop() || owner.Snapshot().State != EForegroundState::Stopped ||
                    result != EForegroundWork::Completed || !observe(Boundary::Completed))
                    return refused;
                ++state.Next;
                ++state.Generation;
                state.Schema = checkpoint::Schema;
            }

            // Preserve an abandoned stage as evidence. Never adopt or overwrite it.
            const auto bytes = checkpoint::Encode(state);
            File stage{storage.Create()};
            if (stage.Value == Invalid || !observe(Boundary::Created) ||
                !storage.Write(stage.Value, bytes) || !observe(Boundary::Written) ||
                !storage.Flush(stage.Value) || !stage.Finish() || !observe(Boundary::Flushed))
                return refused;
            committing = true;
            Record confirmed{};
            if (!storage.Replace(initialize) || !observe(Boundary::Replaced) ||
                !storage.Synchronize() || !observe(Boundary::Synchronized) ||
                !storage.Read(confirmed) || bytes != confirmed || !observe(Boundary::Verified))
                return uncertain;
            return state;
        }
        catch (...)
        {
            return committing ? uncertain : refused;
        }
    }
} // namespace ue::host
