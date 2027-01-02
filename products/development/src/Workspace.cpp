#include <ue/development/Workspace.hpp>

#include "PortablePath.hpp"
#include "WorkspaceToolAccess.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <cstring>
#include <windows.h>
#elif defined(__linux__)
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#error Unsupported workspace platform
#endif

namespace ue::development
{
    namespace
    {
        using Identity = WorkspaceFileIdentity;
        namespace fs = std::filesystem;

        std::error_code Denied() noexcept
        {
            return std::make_error_code(std::errc::permission_denied);
        }

        std::error_code Invalid() noexcept
        {
            return std::make_error_code(std::errc::invalid_argument);
        }

        std::error_code TooLarge() noexcept
        {
            return std::make_error_code(std::errc::file_too_large);
        }

        std::error_code NativeError() noexcept
        {
#if defined(_WIN32)
            return {static_cast<int>(GetLastError()), std::system_category()};
#else
            return {errno, std::generic_category()};
#endif
        }

        class NativeHandle final
        {
        public:
#if defined(_WIN32)
            using Value = HANDLE;
            static Value InvalidValue() noexcept
            {
                return INVALID_HANDLE_VALUE;
            }
#else
            using Value = int;
            static Value InvalidValue() noexcept
            {
                return -1;
            }
#endif
            explicit NativeHandle(Value value = InvalidValue()) noexcept : Value_(value)
            {
            }

            NativeHandle(const NativeHandle&) = delete;
            NativeHandle& operator=(const NativeHandle&) = delete;

            NativeHandle(NativeHandle&& other) noexcept
                : Value_(std::exchange(other.Value_, InvalidValue()))
            {
            }

            NativeHandle& operator=(NativeHandle&& other) noexcept
            {
                if (this != &other)
                {
                    (void)Close();
                    Value_ = std::exchange(other.Value_, InvalidValue());
                }
                return *this;
            }

            ~NativeHandle()
            {
                (void)Close();
            }

            [[nodiscard]] Value Get() const noexcept
            {
                return Value_;
            }

            [[nodiscard]] bool Valid() const noexcept
            {
                return Value_ != InvalidValue();
            }

            [[nodiscard]] std::error_code Close() noexcept
            {
                if (!Valid())
                    return {};
                const auto value = std::exchange(Value_, InvalidValue());
#if defined(_WIN32)
                if (!CloseHandle(value))
                    return NativeError();
#else
                // Do not retry close after EINTR: the descriptor may have been reused.
                if (close(value) != 0)
                    return NativeError();
#endif
                return {};
            }

        private:
            Value Value_;
        };

        struct SNode
        {
            NativeHandle Handle;
            Identity Id{};
            fs::path Path;
        };

        using Chain = std::vector<SNode>;

#if defined(_WIN32)
        [[nodiscard]] TResult<Identity> FileIdentity(const NativeHandle& handle) noexcept
        {
            FILE_ID_INFO info{};
            if (!GetFileInformationByHandleEx(handle.Get(), FileIdInfo, &info, sizeof(info)))
                return std::unexpected(NativeError());
            Identity result{};
            result[0] = info.VolumeSerialNumber;
            static_assert(sizeof(info.FileId.Identifier) == 16);
            std::memcpy(result.data() + 1, info.FileId.Identifier, 16);
            return result;
        }

        [[nodiscard]] bool IsExactPath(const NativeHandle& handle, const fs::path& path)
        {
            // Fixed local drive and exact long spelling, not a short-name alias.
            std::wstring expected = L"\\\\?\\";
            expected += path.native();
            const auto required = GetFinalPathNameByHandleW(handle.Get(), nullptr, 0,
                                                            FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (required == 0 || required > 32768)
                return false;
            std::wstring actual(required, L'\0');
            const auto count = GetFinalPathNameByHandleW(handle.Get(), actual.data(), required,
                                                         FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (count == 0 || count >= required)
                return false;
            actual.resize(count);
            return actual == expected;
        }

        [[nodiscard]] bool SafeNativeComponent(const fs::path& part) noexcept
        {
            const auto& text = part.native();
            return !text.empty() && text != L"." && text != L".." && text.back() != L'.' &&
                   text.back() != L' ' && text.find_first_of(L":/\\*?\"<>|") == text.npos &&
                   text.find(L'\0') == text.npos &&
                   std::none_of(text.begin(), text.end(), [](wchar_t c) { return c < 32; });
        }

        [[nodiscard]] TResult<SNode> OpenDirectory(const fs::path& path, const SNode*)
        {
            NativeHandle handle{CreateFileW(
                path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
            if (!handle.Valid())
                return std::unexpected(NativeError());
            BY_HANDLE_FILE_INFORMATION info{};
            FILE_CASE_SENSITIVE_INFO sensitivity{};
            if (!GetFileInformationByHandle(handle.Get(), &info))
                return std::unexpected(NativeError());
            if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
                (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 ||
                !GetFileInformationByHandleEx(handle.Get(), FileCaseSensitiveInfo, &sensitivity,
                                              sizeof(sensitivity)) ||
                sensitivity.Flags != 0 || !IsExactPath(handle, path))
                return std::unexpected(Denied());
            auto identity = FileIdentity(handle);
            if (!identity)
                return std::unexpected(identity.error());
            return SNode{std::move(handle), *identity, path};
        }
#else
        [[nodiscard]] TResult<Identity> FileIdentity(const NativeHandle& handle) noexcept
        {
            struct stat info{};
            if (fstat(handle.Get(), &info) != 0)
                return std::unexpected(NativeError());
            return Identity{static_cast<std::uint64_t>(info.st_dev),
                            static_cast<std::uint64_t>(info.st_ino), 0};
        }

        [[nodiscard]] bool SafeNativeComponent(const fs::path& part) noexcept
        {
            const auto& text = part.native();
            return !text.empty() && text != "." && text != ".." && text.find('\0') == text.npos &&
                   text.find('/') == text.npos;
        }

        [[nodiscard]] TResult<SNode> OpenDirectory(const fs::path& path, const SNode* parent)
        {
            constexpr int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
            NativeHandle handle{parent
                                    ? openat(parent->Handle.Get(), path.filename().c_str(), flags)
                                    : open(path.c_str(), flags)};
            if (!handle.Valid())
                return std::unexpected(NativeError());
            struct stat info{};
            if (fstat(handle.Get(), &info) != 0)
                return std::unexpected(NativeError());
            if (!S_ISDIR(info.st_mode))
                return std::unexpected(Denied());
            const Identity identity{static_cast<std::uint64_t>(info.st_dev),
                                    static_cast<std::uint64_t>(info.st_ino), 0};
            return SNode{std::move(handle), identity, path};
        }
#endif

        [[nodiscard]] TResult<Chain> OpenRoot(const fs::path& path)
        {
            if (!path.is_absolute() ||
                path.native().find(fs::path::value_type{}) != fs::path::string_type::npos)
                return std::unexpected(Invalid());
            const auto root = path.root_path();
#if defined(_WIN32)
            const auto& name = root.native();
            if (name.size() != 3 || name[1] != L':' || name[2] != L'\\' ||
                !((name[0] >= L'A' && name[0] <= L'Z') || (name[0] >= L'a' && name[0] <= L'z')) ||
                GetDriveTypeW(root.c_str()) != DRIVE_FIXED)
                return std::unexpected(Denied());
#else
            if (root.native() != "/")
                return std::unexpected(Denied());
#endif
            Chain chain;
            auto current = OpenDirectory(root, nullptr);
            if (!current)
                return std::unexpected(current.error());
            chain.push_back(std::move(*current));
            for (const auto& part : path.relative_path())
            {
                if (!SafeNativeComponent(part))
                    return std::unexpected(Invalid());
                auto child = OpenDirectory(chain.back().Path / part, &chain.back());
                if (!child)
                    return std::unexpected(child.error());
                chain.push_back(std::move(*child));
            }
            // Never admit the entire native drive or filesystem as a workspace root.
            if (chain.size() < 2 || chain.back().Path.native() != path.native())
                return std::unexpected(Denied());
            return chain;
        }

        [[nodiscard]] bool PrivateStaging(const SNode& node) noexcept
        {
#if defined(__linux__)
            struct stat info{};
            return fstat(node.Handle.Get(), &info) == 0 && info.st_uid == geteuid() &&
                   (info.st_mode & (S_IRWXG | S_IRWXO)) == 0;
#else
            // The host policy attests the actual ACL and staging ownership.
            // Directory identity, reparse and final path are checked separately.
            return node.Handle.Valid();
#endif
        }

        [[nodiscard]] TResult<std::uint64_t> FileSize(const NativeHandle& handle) noexcept
        {
#if defined(_WIN32)
            LARGE_INTEGER size{};
            if (!GetFileSizeEx(handle.Get(), &size))
                return std::unexpected(NativeError());
            if (size.QuadPart < 0)
                return std::unexpected(Denied());
            return static_cast<std::uint64_t>(size.QuadPart);
#else
            struct stat info{};
            if (fstat(handle.Get(), &info) != 0)
                return std::unexpected(NativeError());
            if (info.st_size < 0)
                return std::unexpected(Denied());
            return static_cast<std::uint64_t>(info.st_size);
#endif
        }

        [[nodiscard]] bool SameChain(const Chain& left, const Chain& right) noexcept
        {
            if (left.size() != right.size())
                return false;
            for (std::size_t index = 0; index < left.size(); ++index)
            {
                if (left[index].Id != right[index].Id)
                    return false;
            }
            return true;
        }

        [[nodiscard]] bool Overlap(const Chain& left, const Chain& right) noexcept
        {
            const auto contains = [](const Chain& chain, const Identity& id)
            {
                return std::any_of(chain.begin(), chain.end(),
                                   [&](const SNode& node) { return node.Id == id; });
            };
            return contains(left, right.back().Id) || contains(right, left.back().Id);
        }

        struct SParent
        {
            const SNode* Root = nullptr;
            Chain Children;
            fs::path Leaf;
            [[nodiscard]] const SNode& Directory() const noexcept
            {
                return Children.empty() ? *Root : Children.back();
            }
        };

        [[nodiscard]] TResult<SParent> OpenParent(const SNode& root, std::string_view path)
        {
            SParent result;
            result.Root = &root;
            for (;;)
            {
                const auto slash = path.find('/');
                const auto part = fs::path{path.substr(0, slash)};
                if (slash == path.npos)
                {
                    result.Leaf = part;
                    return result;
                }
                const auto& directory = result.Directory();
                auto child = OpenDirectory(directory.Path / part, &directory);
                if (!child)
                    return std::unexpected(child.error());
                if (child->Id[0] != root.Id[0])
                    return std::unexpected(Denied());
                result.Children.push_back(std::move(*child));
                path.remove_prefix(slash + 1);
            }
        }

        [[nodiscard]] TResult<Identity> RegularIdentity(const NativeHandle& handle,
                                                        const SParent& parent)
        {
#if defined(_WIN32)
            BY_HANDLE_FILE_INFORMATION info{};
            if (!GetFileInformationByHandle(handle.Get(), &info))
                return std::unexpected(NativeError());
            if (GetFileType(handle.Get()) != FILE_TYPE_DISK || info.nNumberOfLinks != 1 ||
                (info.dwFileAttributes &
                 (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
                !IsExactPath(handle, parent.Directory().Path / parent.Leaf))
                return std::unexpected(Denied());
#else
            struct stat info{};
            if (fstat(handle.Get(), &info) != 0)
                return std::unexpected(NativeError());
            if (!S_ISREG(info.st_mode) || info.st_nlink != 1)
                return std::unexpected(Denied());
            struct stat named{};
            if (fstatat(parent.Directory().Handle.Get(), parent.Leaf.c_str(), &named,
                        AT_SYMLINK_NOFOLLOW) != 0)
                return std::unexpected(NativeError());
            if (info.st_dev != named.st_dev || info.st_ino != named.st_ino)
                return std::unexpected(Denied());
#endif
            auto identity = FileIdentity(handle);
            if (!identity)
                return std::unexpected(identity.error());
            if ((*identity)[0] != parent.Root->Id[0])
                return std::unexpected(Denied());
            return identity;
        }

        [[nodiscard]] TResult<NativeHandle> OpenRead(const SParent& parent)
        {
#if defined(_WIN32)
            const auto path = parent.Directory().Path / parent.Leaf;
            NativeHandle handle{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                            OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
#else
            struct stat before{};
            if (fstatat(parent.Directory().Handle.Get(), parent.Leaf.c_str(), &before,
                        AT_SYMLINK_NOFOLLOW) != 0)
                return std::unexpected(NativeError());
            if (!S_ISREG(before.st_mode) || before.st_nlink != 1)
                return std::unexpected(Denied());
            NativeHandle handle{openat(parent.Directory().Handle.Get(), parent.Leaf.c_str(),
                                       O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW)};
#endif
            if (!handle.Valid())
                return std::unexpected(NativeError());
            const auto identity = RegularIdentity(handle, parent);
            if (!identity)
                return std::unexpected(identity.error());
#if defined(__linux__)
            if ((*identity)[0] != static_cast<std::uint64_t>(before.st_dev) ||
                (*identity)[1] != static_cast<std::uint64_t>(before.st_ino))
                return std::unexpected(Denied());
#endif
            return handle;
        }

        [[nodiscard]] TResult<NativeHandle> OpenNew(const SParent& parent)
        {
#if defined(_WIN32)
            const auto path = parent.Directory().Path / parent.Leaf;
            NativeHandle handle{CreateFileW(path.c_str(), GENERIC_WRITE | FILE_READ_ATTRIBUTES, 0,
                                            nullptr, CREATE_NEW, FILE_FLAG_OPEN_REPARSE_POINT,
                                            nullptr)};
#else
            NativeHandle handle{openat(parent.Directory().Handle.Get(), parent.Leaf.c_str(),
                                       O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                                       S_IRUSR | S_IWUSR)};
#endif
            if (!handle.Valid())
                return std::unexpected(NativeError());
            return handle;
        }

        [[nodiscard]] TResult<std::size_t> ReadChunk(const NativeHandle& handle,
                                                     std::span<std::byte> bytes) noexcept
        {
#if defined(_WIN32)
            DWORD count = 0;
            if (!ReadFile(handle.Get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count,
                          nullptr))
                return std::unexpected(NativeError());
#else
            const auto count = read(handle.Get(), bytes.data(), bytes.size());
            if (count < 0)
                return std::unexpected(NativeError());
#endif
            return static_cast<std::size_t>(count);
        }

        [[nodiscard]] TResult<std::size_t> WriteChunk(const NativeHandle& handle,
                                                      std::span<const std::byte> bytes) noexcept
        {
#if defined(_WIN32)
            DWORD count = 0;
            if (!WriteFile(handle.Get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count,
                           nullptr))
                return std::unexpected(NativeError());
#else
            const auto count = write(handle.Get(), bytes.data(), bytes.size());
            if (count < 0)
                return std::unexpected(NativeError());
#endif
            return static_cast<std::size_t>(count);
        }

        [[nodiscard]] bool ValidRole(EWorkspaceRole role) noexcept
        {
            return role == EWorkspaceRole::Source || role == EWorkspaceRole::Work ||
                   role == EWorkspaceRole::Output;
        }

        [[nodiscard]] std::size_t RoleIndex(EWorkspaceRole role) noexcept
        {
            return static_cast<std::size_t>(role);
        }

        [[nodiscard]] std::uint64_t NextIncarnation() noexcept
        {
            static std::atomic<std::uint64_t> next{1};
            auto value = next.load(std::memory_order_relaxed);
            while (value != std::numeric_limits<std::uint64_t>::max())
            {
                if (next.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
                    return value;
            }
            return 0;
        }

        [[nodiscard]] bool Declared(std::span<const ProjectRelativePath> entries,
                                    std::string_view path) noexcept
        {
            return std::any_of(entries.begin(), entries.end(), [&](const ProjectRelativePath& entry)
                               { return entry.Text() == path; });
        }
    } // namespace

    struct Workspace::SState
    {
        ProjectDefinition Project;
        WorkspaceRoots Roots;
        SWorkspacePolicy Policy;
        std::uint64_t Id;
        std::array<Chain, 3> Chains;
        bool IncompleteWrite = false;

        [[nodiscard]] bool Allowed(const SWorkspaceRequest& request) const noexcept
        {
            if (!ValidRole(request.Role) || !Policy.Environment(Policy.Context, Id, Roots) ||
                (request.Role == EWorkspaceRole::Source &&
                 (request.Effect != EWorkspaceEffect::Read ||
                  !Declared(Project.Inputs(), request.RelativePath))) ||
                (request.Role == EWorkspaceRole::Output &&
                 !Declared(Project.Outputs(), request.RelativePath)))
                return false;
            return Policy.Authorize(Policy.Context, request);
        }

        [[nodiscard]] TResult<Chain> VerifyRoot(EWorkspaceRole role) const
        {
            const auto index = RoleIndex(role);
            auto fresh = OpenRoot(Roots[index]);
            if (!fresh)
                return std::unexpected(fresh.error());
            if (!SameChain(*fresh, Chains[index]) ||
                (role != EWorkspaceRole::Source && !PrivateStaging(fresh->back())))
                return std::unexpected(Denied());
            return fresh;
        }
    };

    Workspace::Workspace(std::unique_ptr<SState> state) noexcept : State_(std::move(state))
    {
    }

    Workspace::Workspace(Workspace&&) noexcept = default;
    Workspace& Workspace::operator=(Workspace&&) noexcept = default;
    Workspace::~Workspace() = default;

    TResult<Workspace> Workspace::Open(ProjectDefinition project, WorkspaceRoots roots,
                                       SWorkspacePolicy policy) noexcept
    {
        if (!project.HasValue() || !policy.Environment || !policy.Authorize)
            return std::unexpected(Denied());
        const auto id = NextIncarnation();
        if (id == 0 || !policy.Environment(policy.Context, id, roots))
            return std::unexpected(Denied());
        try
        {
            auto state = std::make_unique<SState>(
                SState{std::move(project), std::move(roots), policy, id, {}});
            for (std::size_t index = 0; index < state->Roots.size(); ++index)
            {
                auto chain = OpenRoot(state->Roots[index]);
                if (!chain)
                    return std::unexpected(chain.error());
                if (index != RoleIndex(EWorkspaceRole::Source) && !PrivateStaging(chain->back()))
                    return std::unexpected(Denied());
                for (std::size_t prior = 0; prior < index; ++prior)
                {
                    if (Overlap(*chain, state->Chains[prior]))
                        return std::unexpected(Denied());
                }
                state->Chains[index] = std::move(*chain);
            }
            if (!policy.Environment(policy.Context, id, state->Roots))
                return std::unexpected(Denied());
            return Workspace{std::move(state)};
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (const fs::filesystem_error& error)
        {
            return std::unexpected(error.code());
        }
        catch (const std::length_error&)
        {
            return std::unexpected(Invalid());
        }
    }

    std::uint64_t Workspace::Incarnation() const noexcept
    {
        return State_ ? State_->Id : 0;
    }

    TResult<void>
    detail::WorkspaceToolAccess::Verify(const Workspace& workspace, std::uint64_t incarnation,
                                        const std::filesystem::path& workingDirectory) noexcept
    {
        const auto* state = workspace.State_.get();
        if (!state || state->IncompleteWrite || incarnation == 0 || state->Id != incarnation ||
            !state->Policy.Environment(state->Policy.Context, incarnation, state->Roots))
            return std::unexpected(Denied());
        try
        {
            // Revalidate all admitted roots, not merely the requested directory.
            // Compare exact path spellings and native identities at each level.
            std::array<Chain, 3> freshRoots;
            for (std::size_t index = 0; index < freshRoots.size(); ++index)
            {
                auto fresh = state->VerifyRoot(static_cast<EWorkspaceRole>(index));
                if (!fresh)
                    return std::unexpected(fresh.error());
                freshRoots[index] = std::move(*fresh);
            }
            const auto directory = OpenRoot(workingDirectory);
            if (!directory)
                return std::unexpected(directory.error());
            const bool inside = std::any_of(
                freshRoots.begin(), freshRoots.end(),
                [&](const Chain& root)
                {
                    if (directory->size() < root.size())
                        return false;
                    for (std::size_t index = 0; index < root.size(); ++index)
                    {
                        if ((*directory)[index].Id != root[index].Id ||
                            (*directory)[index].Path.native() != root[index].Path.native())
                            return false;
                    }
                    // Reject a nested volume change, as for workspace file access.
                    for (std::size_t index = root.size(); index < directory->size(); ++index)
                        if ((*directory)[index].Id[0] != root.back().Id[0])
                            return false;
                    return true;
                });
            if (!inside ||
                !state->Policy.Environment(state->Policy.Context, incarnation, state->Roots))
                return std::unexpected(Denied());
            return {};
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
            return std::unexpected(TooLarge());
        }
    }

    TResult<std::vector<std::byte>> Workspace::Read(EWorkspaceRole role,
                                                    const ProjectRelativePath& path,
                                                    std::size_t byteBudget) noexcept
    {
        if (!State_ || State_->IncompleteWrite ||
            !product_detail::ValidateRelativePath(path.Text()))
            return std::unexpected(Denied());
        const SWorkspaceRequest request{State_->Id, role, EWorkspaceEffect::Read, path.Text(),
                                        byteBudget};
        if (!State_->Allowed(request))
            return std::unexpected(Denied());
        try
        {
            std::vector<std::byte> output;
            if (byteBudget > output.max_size())
                return std::unexpected(TooLarge());
            auto root = State_->VerifyRoot(role);
            if (!root)
                return std::unexpected(root.error());
            auto parent = OpenParent(root->back(), path.Text());
            if (!parent)
                return std::unexpected(parent.error());
            if (!State_->Allowed(request))
                return std::unexpected(Denied());
            auto handle = OpenRead(*parent);
            if (!handle)
                return std::unexpected(handle.error());
            const auto initial = RegularIdentity(*handle, *parent);
            if (!initial)
                return std::unexpected(initial.error());
            const auto initialSize = FileSize(*handle);
            if (!initialSize)
                return std::unexpected(initialSize.error());
            if (*initialSize > byteBudget)
                return std::unexpected(TooLarge());
            // Never consume an additional byte outside the authorized budget.
            // Stable trusted namespace and file contents are host prerequisites.
            output.reserve(static_cast<std::size_t>(*initialSize));
            std::array<std::byte, 4096> buffer{};
            while (output.size() < *initialSize)
            {
                if (!State_->Allowed(request))
                    return std::unexpected(Denied());
                const auto remaining = static_cast<std::size_t>(*initialSize) - output.size();
                const auto size = std::min(buffer.size(), remaining);
                const auto count = ReadChunk(*handle, std::span{buffer}.first(size));
                if (!count)
                    return std::unexpected(count.error());
                if (*count == 0 || *count > size)
                    return std::unexpected(std::make_error_code(std::errc::io_error));
                const auto chunk = std::span{buffer}.first(*count);
                output.insert(output.end(), chunk.begin(), chunk.end());
            }
            const auto finalSize = FileSize(*handle);
            if (!finalSize || *finalSize != *initialSize)
                return std::unexpected(finalSize ? Denied() : finalSize.error());
            const auto final = RegularIdentity(*handle, *parent);
            if (!final || *final != *initial)
                return std::unexpected(final ? Denied() : final.error());
            return output;
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (const fs::filesystem_error& error)
        {
            return std::unexpected(error.code());
        }
        catch (const std::length_error&)
        {
            return std::unexpected(TooLarge());
        }
    }

    SCreateOutcome Workspace::Create(EWorkspaceRole role, const ProjectRelativePath& path,
                                     std::span<const std::byte> bytes,
                                     std::size_t byteBudget) noexcept
    {
        SCreateOutcome outcome;
        outcome.Incarnation = Incarnation();
        outcome.Role = role;
        outcome.Error = Denied();
        if (!State_ || State_->IncompleteWrite || role == EWorkspaceRole::Source ||
            !product_detail::ValidateRelativePath(path.Text()))
            return outcome;
        if (bytes.size() > byteBudget)
        {
            outcome.Error = TooLarge();
            return outcome;
        }
        const SWorkspaceRequest request{State_->Id, role, EWorkspaceEffect::Create, path.Text(),
                                        byteBudget};
        if (!State_->Allowed(request))
            return outcome;
        try
        {
            // Own the receipt before the first possible effect.
            outcome.RelativePath = path.Text();
            auto root = State_->VerifyRoot(role);
            if (!root)
            {
                outcome.Error = root.error();
                return outcome;
            }
            auto parent = OpenParent(root->back(), path.Text());
            if (!parent)
            {
                outcome.Error = parent.error();
                return outcome;
            }
            if (!State_->Allowed(request))
                return outcome;
            auto handle = OpenNew(*parent);
            if (!handle)
            {
                outcome.Error = handle.error();
                return outcome;
            }
            State_->IncompleteWrite = true;
            outcome.Phase = ECreatePhase::Incomplete;
            outcome.Cleanup = ECleanupStatus::HostReviewRequired;
            auto raw = FileIdentity(*handle);
            if (raw)
            {
                outcome.Identity = *raw;
                outcome.IdentityKnown = true;
            }
            const auto identity = RegularIdentity(*handle, *parent);
            if (!identity || !raw || *identity != *raw)
            {
                outcome.Error = identity ? Denied() : identity.error();
                return outcome;
            }
            while (!bytes.empty())
            {
                if (!State_->Allowed(request))
                    return outcome;
                const auto chunk = bytes.first(std::min(bytes.size(), std::size_t{65536}));
                const auto count = WriteChunk(*handle, chunk);
                if (!count || *count == 0 || *count > chunk.size())
                {
                    outcome.Error =
                        count ? std::make_error_code(std::errc::io_error) : count.error();
                    return outcome;
                }
                outcome.BytesWritten += *count;
                bytes = bytes.subspan(*count);
            }
            const auto finalSize = FileSize(*handle);
            if (!finalSize || *finalSize != outcome.BytesWritten)
            {
                outcome.Error = finalSize ? Denied() : finalSize.error();
                return outcome;
            }
            const auto final = RegularIdentity(*handle, *parent);
            if (!final || *final != *identity)
            {
                outcome.Error = final ? Denied() : final.error();
                return outcome;
            }
            outcome.Error = handle->Close();
            if (outcome.Error)
                return outcome;
            State_->IncompleteWrite = false;
            outcome.Phase = ECreatePhase::Completed;
            outcome.Cleanup = ECleanupStatus::NotNeeded;
            return outcome;
        }
        catch (const std::bad_alloc&)
        {
            outcome.Error = std::make_error_code(std::errc::not_enough_memory);
        }
        catch (const fs::filesystem_error& error)
        {
            outcome.Error = error.code();
        }
        catch (const std::length_error&)
        {
            outcome.Error = TooLarge();
        }
        return outcome;
    }
} // namespace ue::development
