// Independent trusted wire producer: no UE headers, library or codec reuse.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
    using Bytes = std::vector<std::uint8_t>;
    constexpr std::string_view Semantic = "ue.process.interaction";
    constexpr std::string_view Representation = "ue.boundary.bytes";
    constexpr std::size_t Prefix = 40 + Semantic.size() + Representation.size();
    constexpr std::size_t Description = 409;
    constexpr auto Maximum = std::numeric_limits<std::uint64_t>::max();

    std::uint64_t ReadNumber(std::span<const std::uint8_t> bytes)
    {
        std::uint64_t result = 0;
        for (auto byte : bytes)
            result = result * 256 + byte;
        return result;
    }

    void WriteNumber(std::span<std::uint8_t> bytes, std::uint64_t value)
    {
        for (auto it = bytes.rbegin(); it != bytes.rend(); ++it)
        {
            *it = static_cast<std::uint8_t>(value % 256);
            value /= 256;
        }
    }

    void WriteText(std::span<std::uint8_t> target, std::string_view text)
    {
        if (text.size() > target.size())
            std::abort();
        for (std::size_t i = 0; i < text.size(); ++i)
            target[i] = static_cast<std::uint8_t>(static_cast<unsigned char>(text[i]));
    }

    std::filesystem::path Path(std::string_view text)
    {
        std::u8string bytes;
        for (char c : text)
            bytes.push_back(static_cast<char8_t>(static_cast<unsigned char>(c)));
        return std::filesystem::path{bytes};
    }

#if defined(_WIN32)
    std::string Utf8(std::wstring_view value)
    {
        if (value.empty())
            return {};
        const int length =
            ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                  static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
        if (!length)
            std::abort();
        std::string result(static_cast<std::size_t>(length), '\0');
        if (::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                  static_cast<int>(value.size()), result.data(), length, nullptr,
                                  nullptr) != length)
            std::abort();
        return result;
    }
#endif

    class Stream final
    {
    public:
        explicit Stream(std::uint64_t token)
        {
#if defined(_WIN32)
            Pipe_ = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(token));
            if (::GetFileType(Pipe_) != FILE_TYPE_PIPE ||
                !::SetHandleInformation(Pipe_, HANDLE_FLAG_INHERIT, 0))
                std::abort();
            Event_ = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!Event_)
                std::abort();
#else
            if (token != 3 || ::fcntl(3, F_SETFD, FD_CLOEXEC) != 0)
                std::abort();
#endif
        }

        Stream(const Stream&) = delete;
        Stream& operator=(const Stream&) = delete;
        ~Stream()
        {
#if defined(_WIN32)
            (void)::CloseHandle(Event_);
            (void)::CloseHandle(Pipe_);
#else
            (void)::close(3);
#endif
        }

        bool Read(std::span<std::uint8_t> bytes)
        {
            return Transfer(bytes, false);
        }

        bool Write(std::span<std::uint8_t> bytes)
        {
            return Transfer(bytes, true);
        }

    private:
        bool Transfer(std::span<std::uint8_t> bytes, bool write)
        {
            while (!bytes.empty())
            {
#if defined(_WIN32)
                OVERLAPPED operation{};
                operation.hEvent = Event_;
                (void)::ResetEvent(Event_);
                DWORD done = 0;
                const auto size = static_cast<DWORD>(bytes.size());
                const BOOL ok = write ? ::WriteFile(Pipe_, bytes.data(), size, &done, &operation)
                                      : ::ReadFile(Pipe_, bytes.data(), size, &done, &operation);
                if (!ok)
                {
                    if (::GetLastError() != ERROR_IO_PENDING)
                        return false;
                    if (::WaitForSingleObject(Event_, 15000) != WAIT_OBJECT_0)
                    {
                        (void)::CancelIoEx(Pipe_, &operation);
                        (void)::GetOverlappedResult(Pipe_, &operation, &done, TRUE);
                        return false;
                    }
                    if (!::GetOverlappedResult(Pipe_, &operation, &done, TRUE))
                        return false;
                }
#else
                const auto done = write ? ::send(3, bytes.data(), bytes.size(), MSG_NOSIGNAL)
                                        : ::recv(3, bytes.data(), bytes.size(), 0);
                if (done < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
                {
                    pollfd ready{3, static_cast<short>(write ? POLLOUT : POLLIN), 0};
                    if (::poll(&ready, 1, 15000) > 0)
                        continue;
                    return false;
                }
                if (done < 0)
                    return false;
#endif
                if (done == 0)
                    return false;
                bytes = bytes.subspan(static_cast<std::size_t>(done));
            }
            return true;
        }

#if defined(_WIN32)
        HANDLE Pipe_ = INVALID_HANDLE_VALUE;
        HANDLE Event_ = nullptr;
#endif
    };

    // Fixed independent interpretation of the specified profile, including
    // the complete outer frame prefix and big-endian scalar fields.
    Bytes Frame(std::uint8_t kind, std::uint64_t request, std::span<const std::uint8_t> payload)
    {
        Bytes bytes(Prefix + 9 + payload.size());
        auto view = std::span{bytes};
        WriteText(view.first(4), "UEBF");
        WriteNumber(view.subspan(4, 2), 1);
        WriteNumber(view.subspan(8, 4), bytes.size() - 12);
        WriteNumber(view.subspan(12, 2), Semantic.size());
        WriteNumber(view.subspan(14, 2), Representation.size());
        WriteNumber(view.subspan(16, 4), 1);
        WriteNumber(view.subspan(28, 4), 1);
        WriteText(view.subspan(40, Semantic.size()), Semantic);
        WriteText(view.subspan(40 + Semantic.size(), Representation.size()), Representation);
        bytes[Prefix] = kind;
        WriteNumber(view.subspan(Prefix + 1, 8), request);
        std::copy(payload.begin(), payload.end(), view.begin() + Prefix + 9);
        return bytes;
    }

    std::optional<Bytes> Read(Stream& stream)
    {
        Bytes bytes(12);
        if (!stream.Read(bytes))
            return std::nullopt;
        const auto size = ReadNumber(std::span{bytes}.subspan(8, 4));
        if (size < Prefix + 9 - 12 || size > 32768)
            std::abort();
        bytes.resize(12 + static_cast<std::size_t>(size));
        if (!stream.Read(std::span{bytes}.subspan(12)))
            std::abort();
        const auto expected =
            Frame(bytes[Prefix], ReadNumber(std::span{bytes}.subspan(Prefix + 1, 8)),
                  std::span{bytes}.subspan(Prefix + 9));
        if (bytes != expected)
            std::abort();
        return bytes;
    }

    bool Scalar(Stream& stream, std::uint8_t kind, std::uint64_t id, std::uint64_t value)
    {
        std::array<std::uint8_t, 8> payload{};
        WriteNumber(payload, value);
        auto bytes = Frame(kind, id, payload);
        return stream.Write(bytes);
    }

    void Describe(std::span<std::uint8_t> bytes, std::uint8_t profile, std::string_view id,
                  std::string_view contract)
    {
        bytes[0] = profile;
        WriteNumber(bytes.subspan(1, 4), 1);
        WriteNumber(bytes.subspan(13, 4), 1);
        WriteText(bytes.subspan(25, 128), id);
        WriteText(bytes.subspan(153, 128), "demo.function");
        WriteText(bytes.subspan(281, 128), contract);
    }

    bool Marker(const std::filesystem::path& path, char event)
    {
        if (path.empty())
            return true;
        std::ofstream out{path, std::ios::binary | std::ios::app};
        out.put(event);
        out.flush();
        return static_cast<bool>(out);
    }

    int Run(std::string_view mode, const std::filesystem::path& marker, std::uint64_t token)
    {
        Stream stream{token};
        if (!Marker(marker, 'S'))
            return 60;
        const auto hello = Read(stream);
        if (!hello)
            return 0;
        if (*hello != Frame(1, 0, {}) || !Marker(marker, 'H'))
            return 61;
        Bytes catalog(2 + 2 * Description);
        catalog[1] = 2;
        auto first = std::span{catalog}.subspan(2, Description);
        auto second = std::span{catalog}.subspan(2 + Description, Description);
        Describe(first, 1, "demo.scalar", "demo.scalar_contract");
        Describe(second, 2, mode == "duplicate" ? "demo.scalar" : "demo.protected",
                 "demo.protected_contract");
        if (mode == "profile")
            second[0] = 99;
        if (mode == "padding")
            second[152] = 1;
        if (mode == "contract")
            second[16] = 2;
        if (mode == "count")
            catalog[1] = 65;
        if (mode == "incomplete")
            catalog.pop_back();
        auto reply = Frame(2, 0, catalog);
        if (mode == "version")
            reply[19] = 2;
        if (mode == "unsolicited")
            reply[Prefix] = 6;
        if (!stream.Write(reply))
            return 62;

        std::uint64_t previous = 0;
        while (const auto message = Read(stream))
        {
            const auto view = std::span{*message};
            if (view.size() != Prefix + 19 || view[Prefix] != 3)
                return 63;
            const auto id = ReadNumber(view.subspan(Prefix + 1, 8));
            const auto ordinal = ReadNumber(view.subspan(Prefix + 9, 2));
            const auto input = ReadNumber(view.subspan(Prefix + 11, 8));
            if (id <= previous || ordinal > 1 || !Marker(marker, 'I'))
                return 64;
            previous = id;
            if (mode == "stall")
            {
                // No terminal message, even if the request was received.
                // Wait for explicit host closure, not a sleep-based oracle.
                (void)Read(stream);
                return 0;
            }
            if (input == Maximum)
            {
                if (!Scalar(stream, 7, id, 3))
                    return 0;
                continue;
            }
            if (input == Maximum - 1)
            {
                if (!Scalar(stream, 6, id, 0))
                    return 0;
                continue;
            }
            if (input == Maximum - 2)
            {
                (void)Scalar(stream, 7, id, 999);
                return 0;
            }
            if (input == Maximum - 3)
            {
                (void)Scalar(stream, 6, id + 1, 42);
                return 0;
            }
            if (input == Maximum - 4)
                return 0;
            if (input == Maximum - 5)
            {
                auto truncated = Frame(6, id, std::array<std::uint8_t, 8>{});
                (void)stream.Write(std::span{truncated}.first(5));
                return 0;
            }
            if (ordinal == 0 && input != Maximum - 6)
            {
                if (!Scalar(stream, 6, id, input + 1))
                    return 0;
                continue;
            }
            if (!Scalar(stream, 4, id, input))
                return 0;
            const auto effect = Read(stream);
            if (!effect)
                return 0;
            const auto result = std::span{*effect};
            if (result.size() != Prefix + 17 || result[Prefix] != 5 ||
                ReadNumber(result.subspan(Prefix + 1, 8)) != id || !Marker(marker, 'E'))
                return 65;
            if (input == 77)
            {
                if (!Scalar(stream, 7, id, 3))
                    return 0;
            }
            else if (input == 78)
            {
                (void)Scalar(stream, 4, id, input);
                return 0;
            }
            else if (!Scalar(stream, 6, id, ReadNumber(result.subspan(Prefix + 9)) + 1))
                return 0;
        }
        return 0;
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
{
    if (argc != 4)
        return 2;
    const auto mode = Utf8(argv[1]);
    const auto marker = Utf8(argv[2]);
    return Run(mode, marker == "-" ? std::filesystem::path{} : Path(marker), std::stoull(argv[3]));
}
#else
int main(int argc, char** argv)
{
    if (argc != 4)
        return 2;
    const std::string_view marker{argv[2]};
    return Run(argv[1], marker == "-" ? std::filesystem::path{} : Path(marker),
               std::stoull(argv[3]));
}
#endif
