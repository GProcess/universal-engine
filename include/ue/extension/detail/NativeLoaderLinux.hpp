#pragma once

#include <ue/extension/NativeLoadTypes.hpp>

#include <openssl/err.h>
#include <openssl/evp.h>

#include <bit>
#include <cerrno>
#include <cstdio>
#include <dlfcn.h>
#include <fcntl.h>
#include <link.h>
#include <memory>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ue::extension::detail
{
    using NativeModuleHandle = void*;
    using NativeFileHandle = int;
    inline constexpr NativeFileHandle InvalidNativeFile = -1;

    class NativeFd final
    {
    public:
        explicit NativeFd(int fd = -1) noexcept : Fd_(fd)
        {
        }
        ~NativeFd()
        {
            if (Fd_ >= 0)
                ::close(Fd_);
        }
        NativeFd(const NativeFd&) = delete;
        NativeFd& operator=(const NativeFd&) = delete;
        NativeFd(NativeFd&& other) noexcept : Fd_(other.Release())
        {
        }
        NativeFd& operator=(NativeFd&& other) noexcept
        {
            if (this != &other)
            {
                if (Fd_ >= 0)
                    ::close(Fd_);
                Fd_ = other.Release();
            }
            return *this;
        }
        [[nodiscard]] int Get() const noexcept
        {
            return Fd_;
        }
        [[nodiscard]] int Release() noexcept
        {
            return std::exchange(Fd_, -1);
        }

    private:
        int Fd_;
    };

    class NativeFile final
    {
    public:
        NativeFile(NativeFile&&) noexcept = default;
        NativeFile& operator=(NativeFile&&) noexcept = default;

        [[nodiscard]] static std::expected<NativeFile, SNativeLoadFailure>
        Prepare(const std::filesystem::path& path) noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            if (!path.is_absolute() || path.native().find('\0') != std::string::npos)
                return std::unexpected(detail::NativeFailure(Preparation, InvalidPath));

            NativeFd source{::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
            if (source.Get() < 0)
                return std::unexpected(PosixFailure(Preparation, NativeFailureReason(), errno));
            struct stat status{};
            if (::fstat(source.Get(), &status) != 0)
                return std::unexpected(PosixFailure(Preparation, NativeFailureReason(), errno));
            if (!S_ISREG(status.st_mode))
                return std::unexpected(detail::NativeFailure(Preparation, InvalidPath));
            if (status.st_size > static_cast<off_t>(MaxNativeArtifactBytes))
                return std::unexpected(detail::NativeFailure(Preparation, ArtifactLimit));

            NativeFile file;
            file.Fd_ =
                NativeFd{::memfd_create("ue-native-extension", MFD_CLOEXEC | MFD_ALLOW_SEALING)};
            if (file.Fd_.Get() < 0)
                return std::unexpected(PosixFailure(Preparation, ProtectionUnavailable, errno));

            std::array<unsigned char, 16384> buffer{};
            for (;;)
            {
                const auto received = ::read(source.Get(), buffer.data(), buffer.size());
                if (received < 0)
                {
                    if (errno == EINTR)
                        continue;
                    return std::unexpected(PosixFailure(Preparation, NativeFailureReason(), errno));
                }
                if (received == 0)
                    break;
                const auto count = static_cast<std::size_t>(received);
                if (count > MaxNativeArtifactBytes - file.Size_)
                    return std::unexpected(detail::NativeFailure(Preparation, ArtifactLimit));
                std::size_t offset = 0;
                while (offset < count)
                {
                    const auto written =
                        ::write(file.Fd_.Get(), buffer.data() + offset, count - offset);
                    if (written < 0 && errno == EINTR)
                        continue;
                    if (written <= 0)
                        return std::unexpected(PosixFailure(Preparation, NativeFailureReason(),
                                                            written == 0 ? EIO : errno));
                    offset += static_cast<std::size_t>(written);
                }
                file.Size_ += count;
            }
            if (file.Size_ == 0)
                return std::unexpected(detail::NativeFailure(Preparation, InvalidPath));
            if (::fcntl(file.Fd_.Get(), F_ADD_SEALS, RequiredSeals) != 0)
                return std::unexpected(PosixFailure(Preparation, ProtectionUnavailable, errno));
            const int printed = std::snprintf(file.LoadPath_.data(), file.LoadPath_.size(),
                                              "/proc/self/fd/%d", file.Fd_.Get());
            if (printed <= 0 || static_cast<std::size_t>(printed) >= file.LoadPath_.size())
                return std::unexpected(detail::NativeFailure(Preparation, ProtectionUnavailable));
            if (const auto protection = file.Check(); !protection)
                return std::unexpected(protection.error());

            // Hash the sealed object, not the mutable source or the copy buffer.
            ERR_clear_error();
            const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> hash{EVP_MD_CTX_new(),
                                                                               &EVP_MD_CTX_free};
            if (!hash || EVP_DigestInit_ex(hash.get(), EVP_sha256(), nullptr) != 1)
                return std::unexpected(CryptoFailure());
            std::size_t offset = 0;
            while (offset < file.Size_)
            {
                const auto read = ::pread(file.Fd_.Get(), buffer.data(),
                                          std::min(buffer.size(), file.Size_ - offset),
                                          static_cast<off_t>(offset));
                if (read < 0 && errno == EINTR)
                    continue;
                if (read <= 0)
                    return std::unexpected(
                        PosixFailure(Integrity, NativeFailureReason(), read == 0 ? EIO : errno));
                const auto count = static_cast<std::size_t>(read);
                if (EVP_DigestUpdate(hash.get(), buffer.data(), count) != 1)
                    return std::unexpected(CryptoFailure());
                offset += count;
            }
            DigestBytes bytes{};
            unsigned int length = 0;
            if (EVP_DigestFinal_ex(hash.get(), bytes.data(), &length) != 1 ||
                length != bytes.size())
                return std::unexpected(CryptoFailure());
            file.Digest_ = ToHex(bytes);
            return file;
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Fd_.Get() >= 0;
        }
        [[nodiscard]] std::size_t Size() const noexcept
        {
            return Size_;
        }
        [[nodiscard]] std::string_view Digest() const noexcept
        {
            return {Digest_.data(), Digest_.size()};
        }

        [[nodiscard]] std::expected<void, SNativeLoadFailure> Check() const noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            const auto seals = ::fcntl(Fd_.Get(), F_GET_SEALS);
            if (seals < 0)
                return std::unexpected(PosixFailure(Preparation, ProtectionUnavailable, errno));
            if ((seals & RequiredSeals) != RequiredSeals)
                return std::unexpected(detail::NativeFailure(Preparation, ProtectionUnavailable));
            struct stat held{}, named{};
            if (::fstat(Fd_.Get(), &held) != 0 || ::stat(LoadPath_.data(), &named) != 0)
                return std::unexpected(PosixFailure(Preparation, ProtectionUnavailable, errno));
            if (!S_ISREG(held.st_mode) || held.st_dev != named.st_dev ||
                held.st_ino != named.st_ino || held.st_size != static_cast<off_t>(Size_))
                return std::unexpected(detail::NativeFailure(Preparation, ProtectionUnavailable));
            return {};
        }

        // Called only after all portable pre-execution gates and retention reservation.
        [[nodiscard]] std::expected<NativeModuleHandle, SNativeLoadFailure> Load() const noexcept
        {
            ::dlerror();
            void* module = ::dlopen(LoadPath_.data(), RTLD_NOW | RTLD_LOCAL);
            if (!module)
                return std::unexpected(
                    LoaderFailure(ENativeLoadPhase::Load, ENativeLoadReason::NativeFailure));
            return module;
        }

        [[nodiscard]] std::expected<ue_abi_extension_query_fn, SNativeLoadFailure>
        Query(NativeModuleHandle module) const noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            struct link_map* map = nullptr;
            struct stat held{}, loaded{};
            if (::dlinfo(module, RTLD_DI_LINKMAP, &map) != 0 || !map || !map->l_name)
                return std::unexpected(LoaderFailure(Symbol, ForeignModule));
            if (::fstat(Fd_.Get(), &held) != 0 || ::stat(map->l_name, &loaded) != 0)
                return std::unexpected(PosixFailure(Symbol, ForeignModule, errno));
            if (held.st_dev != loaded.st_dev || held.st_ino != loaded.st_ino)
                return std::unexpected(detail::NativeFailure(Symbol, ForeignModule));
            ::dlerror();
            void* symbol = ::dlsym(module, "ue_extension_query");
            const char* error = ::dlerror();
            if (error || !symbol)
                return std::unexpected(detail::NativeFailure(Symbol, MissingSymbol,
                                                             ENativeErrorDomain::DynamicLoader, 0,
                                                             error ? error : ""));
            Dl_info info{};
            if (::dladdr(symbol, &info) == 0 || reinterpret_cast<std::uintptr_t>(info.dli_fbase) !=
                                                    static_cast<std::uintptr_t>(map->l_addr))
                return std::unexpected(detail::NativeFailure(Symbol, ForeignSymbol));
            return std::bit_cast<ue_abi_extension_query_fn>(symbol);
        }

        [[nodiscard]] NativeFileHandle Release() noexcept
        {
            return Fd_.Release();
        }

    private:
        NativeFile() = default;
        static constexpr int RequiredSeals =
            F_SEAL_WRITE | F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL;
        static constexpr ENativeLoadReason NativeFailureReason() noexcept
        {
            return ENativeLoadReason::NativeFailure;
        }
        static SNativeLoadFailure PosixFailure(ENativeLoadPhase phase, ENativeLoadReason reason,
                                               int code) noexcept
        {
            return detail::NativeFailure(phase, reason, ENativeErrorDomain::Posix,
                                         static_cast<std::uint64_t>(code));
        }
        static SNativeLoadFailure CryptoFailure() noexcept
        {
            return detail::NativeFailure(ENativeLoadPhase::Integrity,
                                         ENativeLoadReason::NativeFailure,
                                         ENativeErrorDomain::OpenSsl, ERR_get_error());
        }
        static SNativeLoadFailure LoaderFailure(ENativeLoadPhase phase,
                                                ENativeLoadReason reason) noexcept
        {
            const char* error = ::dlerror();
            return detail::NativeFailure(phase, reason, ENativeErrorDomain::DynamicLoader, 0,
                                         error ? error : "");
        }
        NativeFd Fd_;
        std::array<char, 64> LoadPath_{};
        DigestText Digest_{};
        std::size_t Size_ = 0;
    };
} // namespace ue::extension::detail
