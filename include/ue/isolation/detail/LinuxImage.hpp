#pragma once

#include <ue/isolation/Admission.hpp>

#include <array>
#include <cstring>
#include <span>
#include <utility>

#if defined(__linux__) && defined(__x86_64__)
#include <cerrno>
#include <elf.h>
#include <fcntl.h>
#include <linux/if_alg.h>
#include <linux/memfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace ue::isolation::detail
{
    inline constexpr std::size_t LinuxMaximumImageBytes = 128U * 1024U * 1024U;

#if defined(__linux__) && defined(__x86_64__)
    [[nodiscard]] inline std::error_code LinuxImageError() noexcept
    {
        return {errno, std::generic_category()};
    }

    class LinuxImageDescriptor final
    {
    public:
        explicit LinuxImageDescriptor(int value = -1) noexcept : Value_(value)
        {
        }
        LinuxImageDescriptor(const LinuxImageDescriptor&) = delete;
        LinuxImageDescriptor& operator=(const LinuxImageDescriptor&) = delete;
        LinuxImageDescriptor(LinuxImageDescriptor&& other) noexcept
            : Value_(std::exchange(other.Value_, -1))
        {
        }
        LinuxImageDescriptor& operator=(LinuxImageDescriptor&&) = delete;
        ~LinuxImageDescriptor()
        {
            Reset();
        }
        void Reset(int value = -1) noexcept
        {
            if (Value_ >= 0)
                (void)::close(Value_);
            Value_ = value;
        }
        [[nodiscard]] int Release() noexcept
        {
            return std::exchange(Value_, -1);
        }
        [[nodiscard]] int Get() const noexcept
        {
            return Value_;
        }

    private:
        int Value_;
    };

    // Linux UAPI values (Linux 6.3+); older or restricted kernels must refuse.
    inline constexpr unsigned int LinuxMemfdExecutable = 0x0010U;
    inline constexpr int LinuxSealExecutable = 0x0020;
    inline constexpr int LinuxImageSeals =
        F_SEAL_SEAL | F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | LinuxSealExecutable;

    [[nodiscard]] inline bool ValidLinuxStaticImage(std::span<const std::byte> bytes) noexcept
    {
        if (bytes.size() < sizeof(Elf64_Ehdr) || bytes.size() > LinuxMaximumImageBytes)
            return false;
        Elf64_Ehdr header{};
        std::memcpy(&header, bytes.data(), sizeof(header));
        if (std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0 ||
            header.e_ident[EI_CLASS] != ELFCLASS64 || header.e_ident[EI_DATA] != ELFDATA2LSB ||
            header.e_ident[EI_VERSION] != EV_CURRENT || header.e_version != EV_CURRENT ||
            header.e_type != ET_EXEC || header.e_machine != EM_X86_64 ||
            header.e_ehsize != sizeof(header) || header.e_phentsize != sizeof(Elf64_Phdr) ||
            !header.e_phnum || header.e_phnum == PN_XNUM || header.e_phoff < sizeof(header) ||
            header.e_phoff > bytes.size() ||
            header.e_phnum > (bytes.size() - header.e_phoff) / sizeof(Elf64_Phdr))
            return false;

        bool entry = false;
        bool stack = false;
        for (std::size_t index = 0; index < header.e_phnum; ++index)
        {
            Elf64_Phdr segment{};
            std::memcpy(&segment, bytes.data() + header.e_phoff + index * sizeof(segment),
                        sizeof(segment));
            if (segment.p_type == PT_INTERP || segment.p_type == PT_DYNAMIC)
                return false;
            if (segment.p_type == PT_GNU_STACK)
            {
                if (stack || (segment.p_flags & PF_X))
                    return false;
                stack = true;
            }
            if (segment.p_type != PT_LOAD)
                continue;
            if (segment.p_filesz > segment.p_memsz || segment.p_offset > bytes.size() ||
                segment.p_filesz > bytes.size() - segment.p_offset ||
                segment.p_memsz > UINT64_MAX - segment.p_vaddr ||
                (segment.p_flags & (PF_W | PF_X)) == (PF_W | PF_X))
                return false;
            if ((segment.p_flags & PF_X) && header.e_entry >= segment.p_vaddr &&
                header.e_entry - segment.p_vaddr < segment.p_filesz)
                entry = true;
        }
        return entry && stack;
    }

    // Hash the owned descriptor with the kernel's SHA-256 implementation.
    // No crypto code, helper executable, or weak fallback is provided here.
    [[nodiscard]] inline TResult<SubjectIdentity> HashLinuxImage(int file) noexcept
    {
        struct stat information{};
        if (::fstat(file, &information) != 0)
            return std::unexpected(LinuxImageError());
        if (!S_ISREG(information.st_mode) || information.st_size <= 0 ||
            static_cast<std::uint64_t>(information.st_size) > LinuxMaximumImageBytes)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));

        const LinuxImageDescriptor algorithm{::socket(AF_ALG, SOCK_SEQPACKET | SOCK_CLOEXEC, 0)};
        if (algorithm.Get() < 0)
            return std::unexpected(LinuxImageError());
        sockaddr_alg address{};
        address.salg_family = AF_ALG;
        std::memcpy(address.salg_type, "hash", sizeof("hash"));
        std::memcpy(address.salg_name, "sha256", sizeof("sha256"));
        if (::bind(algorithm.Get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) !=
            0)
            return std::unexpected(LinuxImageError());
        const LinuxImageDescriptor operation{
            ::accept4(algorithm.Get(), nullptr, nullptr, SOCK_CLOEXEC)};
        if (operation.Get() < 0)
            return std::unexpected(LinuxImageError());

        std::array<std::byte, 16384> buffer{};
        off_t offset = 0;
        while (offset < information.st_size)
        {
            const auto remaining = static_cast<std::uint64_t>(information.st_size - offset);
            const auto count =
                remaining < buffer.size() ? static_cast<std::size_t>(remaining) : buffer.size();
            const auto read = ::pread(file, buffer.data(), count, offset);
            if (read < 0 && errno == EINTR)
                continue;
            if (read < 0)
                return std::unexpected(LinuxImageError());
            if (!read)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            std::size_t sent = 0;
            while (sent < static_cast<std::size_t>(read))
            {
                const auto written =
                    ::send(operation.Get(), buffer.data() + sent,
                           static_cast<std::size_t>(read) - sent, MSG_MORE | MSG_NOSIGNAL);
                if (written < 0 && errno == EINTR)
                    continue;
                if (written < 0)
                    return std::unexpected(LinuxImageError());
                if (!written)
                    return std::unexpected(std::make_error_code(std::errc::io_error));
                sent += static_cast<std::size_t>(written);
            }
            offset += read;
        }
        ssize_t finalized;
        do
        {
            finalized = ::send(operation.Get(), "", 0, MSG_NOSIGNAL);
        } while (finalized < 0 && errno == EINTR);
        if (finalized < 0)
            return std::unexpected(LinuxImageError());
        SubjectIdentity result{};
        ssize_t received;
        do
        {
            received = ::recv(operation.Get(), result.data(), result.size(), MSG_TRUNC);
        } while (received < 0 && errno == EINTR);
        if (received < 0)
            return std::unexpected(LinuxImageError());
        if (received != static_cast<ssize_t>(result.size()))
            return std::unexpected(std::make_error_code(std::errc::io_error));
        return result;
    }

    [[nodiscard]] inline TResult<void> VerifyLinuxImage(int file, std::size_t size,
                                                        const SubjectIdentity& expected) noexcept
    {
        const auto seals = ::fcntl(file, F_GET_SEALS);
        if (seals < 0)
            return std::unexpected(LinuxImageError());
        if ((seals & LinuxImageSeals) != LinuxImageSeals)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        const auto flags = ::fcntl(file, F_GETFD);
        if (flags < 0)
            return std::unexpected(LinuxImageError());
        struct stat information{};
        if (::fstat(file, &information) != 0)
            return std::unexpected(LinuxImageError());
        if (!(flags & FD_CLOEXEC) || !S_ISREG(information.st_mode) ||
            (information.st_mode & 07777U) != 0500U || information.st_size <= 0 ||
            static_cast<std::uint64_t>(information.st_size) != size)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        const auto digest = HashLinuxImage(file);
        if (!digest)
            return std::unexpected(digest.error());
        if (*digest != expected)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        return {};
    }

    [[nodiscard]] inline TResult<LinuxImageDescriptor>
    PrepareLinuxImage(std::span<const std::byte> bytes, const SubjectIdentity& expected) noexcept
    {
        if (!ValidLinuxStaticImage(bytes))
            return std::unexpected(std::make_error_code(std::errc::executable_format_error));
        const auto descriptor = ::syscall(SYS_memfd_create, "ue-image",
                                          MFD_CLOEXEC | MFD_ALLOW_SEALING | LinuxMemfdExecutable);
        if (descriptor < 0)
            return std::unexpected(LinuxImageError());
        LinuxImageDescriptor file{static_cast<int>(descriptor)};
        std::size_t offset = 0;
        while (offset < bytes.size())
        {
            const auto written = ::write(file.Get(), bytes.data() + offset, bytes.size() - offset);
            if (written < 0 && errno == EINTR)
                continue;
            if (written < 0)
                return std::unexpected(LinuxImageError());
            if (!written)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            offset += static_cast<std::size_t>(written);
        }
        if (::fchmod(file.Get(), 0500) != 0 ||
            ::fcntl(file.Get(), F_ADD_SEALS, LinuxImageSeals) != 0)
            return std::unexpected(LinuxImageError());
        const auto verified = VerifyLinuxImage(file.Get(), bytes.size(), expected);
        if (!verified)
            return std::unexpected(verified.error());
        return file;
    }
#endif
} // namespace ue::isolation::detail
