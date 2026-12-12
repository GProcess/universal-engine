#include "linux_inputs.hpp"

#include <cerrno>
#include <charconv>
#include <ctime>
#include <limits>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace universal::native_system {
namespace {

struct FileDescriptor {
    const int value;
    ~FileDescriptor() {
        (void)close(value);
    }
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    explicit FileDescriptor(int descriptor) : value(descriptor) {
    }
};

File read_system_file(const char* path, std::size_t limit, std::size_t& remaining,
                      bool allow_absence) {
    const auto descriptor = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (descriptor == -1) {
        const int error = errno;
        if (error == ENOENT && allow_absence) {
            return std::nullopt;
        }
        return std::unexpected(posix_error(error));
    }
    const FileDescriptor file{descriptor};
    struct stat status{};
    if (fstat(file.value, &status) == -1) {
        const int error = errno;
        return std::unexpected(posix_error(error));
    }
    if (!S_ISREG(status.st_mode)) {
        return fail();
    }
    auto content = read_bounded(
        [&file](std::span<char> buffer) -> Result<std::size_t> {
            const auto count = read(file.value, buffer.data(), buffer.size());
            if (count < 0) {
                const int error = errno;
                return std::unexpected(posix_error(error));
            }
            return static_cast<std::size_t>(count);
        },
        limit, remaining);
    if (!content) {
        return std::unexpected(std::move(content).error());
    }
    return std::move(*content);
}

File read_optional_file(const char* path, std::size_t limit, std::size_t& remaining) {
    return read_system_file(path, limit, remaining, true);
}

constexpr bool horizontal_space(char ch) {
    return ch == ' ' || ch == '\t';
}

void skip_space(std::string_view& text) {
    while (!text.empty() && horizontal_space(text.front())) {
        text.remove_prefix(1);
    }
}

std::string_view take_line(std::string_view& text) {
    const auto newline = text.find('\n');
    auto line = text.substr(0, newline);
    if (newline == text.npos) {
        text = {};
    } else {
        text.remove_prefix(newline + 1);
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
    }
    return line;
}

bool assignment_tail(std::string_view tail) {
    if (tail.empty()) {
        return true;
    }
    if (!horizontal_space(tail.front())) {
        return false;
    }
    skip_space(tail);
    return tail.empty() || tail.starts_with('#');
}

std::optional<std::string> release_value(std::string_view text) {
    if (!text.starts_with('=')) {
        return std::nullopt;
    }
    text.remove_prefix(1);
    char quote = '\0';
    if (text.starts_with('\'') || text.starts_with('"')) {
        quote = text.front();
        text.remove_prefix(1);
    }
    bool closed = quote == '\0';
    std::string value;
    while (!text.empty()) {
        const char ch = text.front();
        if (quote == '\0' && horizontal_space(ch)) {
            break;
        }
        text.remove_prefix(1);
        if (ch == quote && quote != '\0') {
            closed = true;
            break;
        }
        if (ch == '\\' && quote != '\'') {
            if (text.empty()) {
                return std::nullopt;
            }
            if (quote == '\0' || std::string_view{"\"\\$\x60"}.contains(text.front())) {
                value.push_back(text.front());
                text.remove_prefix(1);
                continue;
            }
        }
        if ((quote != '\'' && (ch == '$' || ch == '\x60')) ||
            (quote == '\0' && std::string_view{"\"';|&<>()"}.contains(ch))) {
            return std::nullopt;
        }
        value.push_back(ch);
    }
    if (!closed || !assignment_tail(text) || !valid_text(value)) {
        return std::nullopt;
    }
    return value;
}

constexpr bool key_char(char ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
           ch == '_';
}

Result<OsInfo> parse_release(std::string_view text, std::string_view arch) {
    struct Definition {
        bool seen = false;
        std::optional<std::string> value;
    };
    Definition name;
    Definition version;
    while (!text.empty()) {
        auto line = take_line(text);
        skip_space(line);
        const auto end = std::find_if_not(line.begin(), line.end(), key_char);
        const std::string_view key{line.begin(), end};
        auto* field = key == "NAME" ? &name : key == "VERSION_ID" ? &version : nullptr;
        if (field) {
            field->seen = true;
            field->value = release_value(line.substr(key.size()));
        }
    }
    if ((name.seen && !name.value) || (version.seen && !version.value)) {
        return fail();
    }
    return OsInfo{"linux", name.value ? std::move(*name.value) : "Linux", std::string{arch},
                  std::move(version.value)};
}

template <typename UInt> bool take_decimal(std::string_view& text, UInt& value) {
    if (text.empty() || text.front() < '0' || text.front() > '9') {
        return false;
    }
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{}) {
        return false;
    }
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    return true;
}

std::optional<std::uint64_t> kilobytes(std::string_view text) {
    if (!text.starts_with(':')) {
        return std::nullopt;
    }
    text.remove_prefix(1);
    skip_space(text);
    std::uint64_t value = 0;
    if (!take_decimal(text, value) || text.empty() || !horizontal_space(text.front())) {
        return std::nullopt;
    }
    skip_space(text);
    if (!text.starts_with("kB")) {
        return std::nullopt;
    }
    text.remove_prefix(2);
    skip_space(text);
    if (!text.empty() || value > std::numeric_limits<std::uint64_t>::max() / 1024) {
        return std::nullopt;
    }
    return value * 1024;
}

struct CpuRange {
    std::uint32_t first;
    std::uint32_t last;
};

std::vector<CpuRange> cpu_ranges(std::string_view text) {
    if (text.ends_with('\n')) {
        text.remove_suffix(1);
    }
    std::vector<CpuRange> ranges;
    for (;;) {
        CpuRange range{};
        if (!take_decimal(text, range.first)) {
            return {};
        }
        range.last = range.first;
        if (text.starts_with('-')) {
            text.remove_prefix(1);
            if (!take_decimal(text, range.last) || range.last < range.first) {
                return {};
            }
        }
        ranges.push_back(range);
        if (text.empty()) {
            break;
        }
        if (!text.starts_with(',')) {
            return {};
        }
        text.remove_prefix(1);
    }
    std::ranges::sort(ranges, {}, &CpuRange::first);
    for (std::size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i - 1].last >= ranges[i].first) {
            return {};
        }
    }
    return ranges;
}

std::vector<std::uint32_t> online_cpus(std::string_view text, std::uint32_t logical) {
    const auto ranges = cpu_ranges(text);
    std::uint64_t count = 0;
    for (const auto& range : ranges) {
        count += std::uint64_t{range.last} - range.first + 1;
    }
    if (count != logical) {
        return {};
    }
    std::vector<std::uint32_t> online;
    online.reserve(logical);
    for (const auto& range : ranges) {
        for (auto cpu = std::uint64_t{range.first}; cpu <= range.last; ++cpu) {
            online.push_back(static_cast<std::uint32_t>(cpu));
        }
    }
    return online;
}

File read_siblings(std::uint32_t cpu, const FileReader& read_file, std::size_t& remaining) {
    const std::string base = "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/topology/";
    auto file = read_file((base + "core_cpus_list").c_str(), cpu_list_limit, remaining);
    if (file && !*file) {
        return read_file((base + "thread_siblings_list").c_str(), cpu_list_limit, remaining);
    }
    return file;
}

std::vector<std::size_t> intersect(std::string_view text,
                                   const std::vector<std::uint32_t>& online) {
    const auto ranges = cpu_ranges(text);
    std::vector<std::size_t> members;
    auto range = ranges.begin();
    for (std::size_t i = 0; i < online.size() && range != ranges.end(); ++i) {
        while (range != ranges.end() && range->last < online[i]) {
            ++range;
        }
        if (range != ranges.end() && range->first <= online[i]) {
            members.push_back(i);
        }
    }
    return members;
}

Result<std::optional<std::uint32_t>> physical_cores(std::uint32_t logical,
                                                    const FileReader& read_file) {
    std::size_t remaining = topology_limit;
    auto file = read_file("/sys/devices/system/cpu/online", cpu_list_limit, remaining);
    if (!file) {
        return std::unexpected(std::move(file).error());
    }
    if (!*file) {
        return std::nullopt;
    }
    const auto online = online_cpus(**file, logical);
    if (online.empty()) {
        return std::nullopt;
    }

    // Index by position in the bounded online list, never by the native CPU identifier.
    const auto unassigned = online.size();
    std::vector<std::size_t> group(online.size(), unassigned);
    std::vector<std::size_t> group_size(online.size());
    std::uint32_t count = 0;
    bool reliable = true;
    for (std::size_t i = 0; i < online.size(); ++i) {
        auto siblings = read_siblings(online[i], read_file, remaining);
        if (!siblings) {
            return std::unexpected(std::move(siblings).error());
        }
        if (!*siblings) {
            reliable = false;
        }
        // Continue acquisition after inconsistent data so a later I/O failure is preserved.
        if (!reliable) {
            continue;
        }
        const auto members = intersect(**siblings, online);
        if (!std::ranges::binary_search(members, i)) {
            reliable = false;
            continue;
        }
        const auto owner = members.front();
        if (group[i] == unassigned) {
            if (std::ranges::any_of(members,
                                    [&](auto member) { return group[member] != unassigned; })) {
                reliable = false;
                continue;
            }
            for (const auto member : members) {
                group[member] = owner;
            }
            group_size[owner] = members.size();
            ++count;
        } else if (group[i] != owner || group_size[owner] != members.size() ||
                   std::ranges::any_of(members,
                                       [&](auto member) { return group[member] != owner; })) {
            reliable = false;
        }
    }
    if (!reliable) {
        return std::nullopt;
    }
    return count;
}

Result<utsname> read_uname() {
    utsname info{};
    if (uname(&info) == -1) {
        const int error = errno;
        return std::unexpected(posix_error(error));
    }
    return info;
}

class LinuxProvider final : public SystemProvider {
  public:
    Result<OsInfo> read_os() override {
        return read_section(
            "system.os.read",
            []() -> Result<OsInfo> {
                auto info = read_uname();
                if (!info) {
                    return std::unexpected(std::move(info).error());
                }
                auto machine = uname_text(info->machine);
                if (!machine) {
                    return std::unexpected(std::move(machine).error());
                }
                return linux_os(*machine, read_optional_file);
            },
            validate_os);
    }

    Result<CpuInfo> read_cpu() override {
        return read_section(
            "system.cpu.read",
            [] {
                errno = 0;
                const auto logical = sysconf(_SC_NPROCESSORS_ONLN);
                const int error = logical == -1 ? errno : 0;
                return linux_cpu(logical, error, read_optional_file);
            },
            validate_cpu);
    }

    Result<MemoryInfo> read_memory() override {
        return read_section(
            "system.memory.read",
            []() -> Result<MemoryInfo> {
                std::size_t remaining = system_file_limit;
                auto file = read_system_file("/proc/meminfo", system_file_limit, remaining, false);
                if (!file) {
                    return std::unexpected(std::move(file).error());
                }
                return parse_meminfo(**file);
            },
            validate_memory);
    }

    Result<std::chrono::milliseconds> read_uptime() override {
        return read_section(
            "system.uptime.read",
            []() -> Result<std::chrono::milliseconds> {
                timespec time{};
                if (clock_gettime(CLOCK_BOOTTIME, &time) == -1) {
                    const int error = errno;
                    if (error == EINVAL) {
                        return std::unexpected(
                            Error{ErrorCode::unsupported,
                                  NativeError{NativeErrorDomain::posix_errno,
                                              static_cast<std::uint32_t>(error)}});
                    }
                    return std::unexpected(posix_error(error));
                }
                return linux_uptime(time.tv_sec, time.tv_nsec);
            },
            validate_uptime);
    }

    Result<std::string> read_hostname() override {
        return read_section(
            "system.hostname.read",
            []() -> Result<std::string> {
                auto info = read_uname();
                if (!info) {
                    return std::unexpected(std::move(info).error());
                }
                auto name = uname_text(info->nodename);
                if (!name) {
                    return std::unexpected(std::move(name).error());
                }
                return std::string{*name};
            },
            validate_hostname);
    }
};

} // namespace

Error posix_error(int code) {
    auto generic = ErrorCode::unavailable;
    switch (code) {
    case EACCES:
    case EPERM:
        generic = ErrorCode::permission_denied;
        break;
    case ENOSYS:
    case EOPNOTSUPP:
        generic = ErrorCode::unsupported;
        break;
    case ENOMEM:
    case ENOBUFS:
    case EMFILE:
    case ENFILE:
        generic = ErrorCode::resource_exhausted;
        break;
    case ETIMEDOUT:
        generic = ErrorCode::timeout;
        break;
    }
    return Error{generic,
                 NativeError{NativeErrorDomain::posix_errno, static_cast<std::uint32_t>(code)}};
}

Result<OsInfo> linux_os(std::string_view machine, const FileReader& read_file) {
    constexpr std::array<std::string_view, 7> supported_names{
        "x86_64", "aarch64", "riscv64", "ppc64", "ppc64le", "s390x", "loongarch64"};
    if (std::ranges::find(supported_names, machine) == supported_names.end()) {
        return fail();
    }
    std::size_t remaining = system_file_limit;
    auto file = read_file("/etc/os-release", system_file_limit, remaining);
    if (file && !*file) {
        file = read_file("/usr/lib/os-release", system_file_limit, remaining);
    }
    if (!file) {
        return std::unexpected(std::move(file).error());
    }
    const std::string_view text = *file ? std::string_view{**file} : std::string_view{};
    return parse_release(text, machine == "x86_64" ? "x86-64" : machine);
}

Result<MemoryInfo> parse_meminfo(std::string_view text) {
    std::optional<std::uint64_t> total;
    std::optional<std::uint64_t> available;
    while (!text.empty()) {
        const auto line = take_line(text);
        const auto end = std::find_if_not(line.begin(), line.end(), key_char);
        const std::string_view key{line.begin(), end};
        auto* field = key == "MemTotal" ? &total : key == "MemAvailable" ? &available : nullptr;
        if (field) {
            if (*field) {
                return fail();
            }
            *field = kilobytes(line.substr(key.size()));
            if (!*field) {
                return fail();
            }
        }
    }
    if (!total || !available || *total == 0 || *available > *total) {
        return fail();
    }
    return MemoryInfo{*total, *available, MemoryAvailabilityMethod::estimated_without_swapping};
}

Result<CpuInfo> linux_cpu(long logical, int error, const FileReader& read_file) {
    if (logical == -1 && error != 0) {
        return std::unexpected(posix_error(error));
    }
    if (logical <= 0 || !std::in_range<std::uint32_t>(logical)) {
        return fail();
    }
    CpuInfo cpu{static_cast<std::uint32_t>(logical), std::nullopt, std::nullopt};
    if (cpu.online_logical_processors <= topology_cpu_limit) {
        auto cores = physical_cores(cpu.online_logical_processors, read_file);
        if (!cores) {
            return std::unexpected(std::move(cores).error());
        }
        cpu.physical_cores = *cores;
    }
    return cpu;
}

Result<std::chrono::milliseconds> linux_uptime(std::int64_t seconds, std::int64_t nanoseconds) {
    if (seconds < 0 || nanoseconds < 0 || nanoseconds >= 1'000'000'000) {
        return fail();
    }
    using Milliseconds = std::chrono::milliseconds;
    const auto fraction = nanoseconds / 1'000'000;
    if (seconds > (Milliseconds::max().count() - fraction) / 1'000) {
        return fail();
    }
    return Milliseconds{static_cast<Milliseconds::rep>(seconds * 1'000 + fraction)};
}

} // namespace universal::native_system

namespace universal {

Result<std::unique_ptr<SystemProvider>> make_native_system_provider() {
    return native_system::make_provider<native_system::LinuxProvider>();
}

} // namespace universal
