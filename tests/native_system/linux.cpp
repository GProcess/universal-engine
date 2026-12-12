#include "linux_inputs.hpp"

#include "check.hpp"

#include <bit>
#include <cerrno>
#include <map>
#include <vector>

namespace {

using namespace universal;
using namespace universal::native_system;
using namespace native_test;
using namespace std::chrono;

constexpr auto posix = NativeErrorDomain::posix_errno;
constexpr auto unavailable = ErrorCode::unavailable;
constexpr auto denied = ErrorCode::permission_denied;
constexpr auto exhausted = ErrorCode::resource_exhausted;
constexpr auto unsupported = ErrorCode::unsupported;
constexpr auto os_release = "/etc/os-release";
constexpr auto vendor_release = "/usr/lib/os-release";
constexpr auto online = "/sys/devices/system/cpu/online";

std::string sibling_path(std::uint32_t cpu, bool modern = true) {
    return "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/topology/" +
           (modern ? "core_cpus_list" : "thread_siblings_list");
}

struct SimulatedBytes {
    std::string_view text;
    std::size_t chunk = 4096;
    int final_error = 0;

    Result<std::size_t> operator()(std::span<char> buffer) {
        if (text.empty() && final_error != 0) {
            return std::unexpected(posix_error(final_error));
        }
        const auto count = std::min({buffer.size(), text.size(), chunk});
        std::ranges::copy(text.substr(0, count), buffer.begin());
        text.remove_prefix(count);
        return count;
    }
};

struct SimulatedFiles {
    std::map<std::string, std::expected<std::string, int>, std::less<>> files;
    std::vector<std::string> calls;

    FileReader reader() {
        return [this](const char* path, std::size_t limit, std::size_t& remaining) -> File {
            calls.emplace_back(path);
            const auto file = files.find(path);
            if (file == files.end()) {
                return std::nullopt;
            }
            if (!file->second) {
                return std::unexpected(posix_error(file->second.error()));
            }
            auto text = read_bounded(SimulatedBytes{*file->second}, limit, remaining);
            if (!text) {
                return std::unexpected(std::move(text).error());
            }
            return std::move(*text);
        };
    }
};

void test_text_and_files() {
    constexpr std::string_view invalid[] = {"",
                                            {"x\0x", 3},
                                            "x\t",
                                            "x\x7F",
                                            "\xC2\x80",
                                            "\xC2\x9F",
                                            "\xC0\xAF",
                                            "\xE0\x80\xAF",
                                            "\xED\xA0\x80",
                                            "\xF4\x90\x80\x80",
                                            "\xF0\x9F\x8C",
                                            "\xE2\x20\x80",
                                            "\x80",
                                            "\xFF"};
    for (const auto text : invalid) {
        check(!valid_text(text));
    }
    check(valid_text("local-\xC3\x89-\xE2\x80\xA0-\xF0\x9F\x8C\x8D.example"));
    const char hostname[] = "local-\xC3\x89.example";
    const char unterminated[] = {'n', 'o'};
    check(uname_text(hostname) == std::string_view{hostname});
    check_error(uname_text(unterminated), unavailable);

    for (const auto limit : {cpu_list_limit, system_file_limit}) {
        const std::string exact(limit, 'x');
        std::size_t remaining = limit;
        auto value = read_bounded(SimulatedBytes{exact, 53}, limit, remaining);
        check(value == exact && remaining == 0);

        const std::string excess(limit + 1, 'y');
        remaining = limit + 1;
        check_error(read_bounded(SimulatedBytes{excess}, limit, remaining), unavailable);
        check(remaining == 0);
    }
    std::size_t remaining = 100;
    const auto failure = read_bounded(SimulatedBytes{"partial", 2, EIO}, 100, remaining);
    check_native(failure, unavailable, posix, EIO);
    check(remaining == 93);
    remaining = 4;
    check_native(read_bounded(SimulatedBytes{"test", 4, EINTR}, 100, remaining), unavailable, posix,
                 EINTR);
}

void test_os_release() {
    SimulatedFiles files;
    auto source = files.reader();
    auto os = linux_os("x86_64", source);
    check(os && os->name == "Linux" && !os->version && os->native_architecture == "x86-64");
    check(files.calls == std::vector<std::string>{os_release, vendor_release});

    files.files[vendor_release] = "NAME='Vendor Linux'\nVERSION_ID=12";
    os = linux_os("aarch64", source);
    check(os && os->name == "Vendor Linux" && os->version == "12" &&
          os->native_architecture == "aarch64");

    files.files[os_release] = "# comment\r\n\t\nNAME='Earlier'\nIGNORED=\"\n"
                              "NAME=\"Syst\xc3\xa8me \\\"Local\\\" \\$ \\\\ \\q\"";
    files.calls.clear();
    os = linux_os("x86_64", source);
    check(os && os->name == "Syst\xc3\xa8me \"Local\" $ \\ \\q" && !os->version);
    check(files.calls == std::vector<std::string>{os_release});

    files.files[os_release] = "NAME=Local\\ OS # note\nVERSION_ID='a\\b$'";
    os = linux_os("x86_64", source);
    check(os && os->name == "Local OS" && os->version == "a\\b$");
    files.files[os_release] = "NAME='broken\nNAME=Last\nVERSION_ID=\"9\"";
    os = linux_os("x86_64", source);
    check(os && os->name == "Last" && os->version == "9");

    constexpr const char* malformed[] = {"NAME=\"open",
                                         "NAME='joined'\"tokens\"",
                                         "NAME",
                                         "NAME=unescaped space",
                                         "NAME=$VAR",
                                         "NAME=bad\\",
                                         "NAME=\xC2\x85",
                                         "NAME=''",
                                         "VERSION_ID=\"unterminated",
                                         "VERSION_ID=8;"};
    for (const auto bad : malformed) {
        files.files[os_release] = std::string{"NAME=Old\nVERSION_ID=1\n"} + bad;
        files.calls.clear();
        const auto result = linux_os("x86_64", source);
        check_error(result, unavailable);
        check(!result.error().native_error() &&
              files.calls == std::vector<std::string>{os_release});
    }
    files.files[os_release] = std::string{"NAME=ok\0oops", 12};
    check_error(linux_os("x86_64", source), unavailable);
    files.files[os_release] = std::unexpected(EACCES);
    files.calls.clear();
    auto error =
        read_section("system.os.read", [&] { return linux_os("x86_64", source); }, validate_os);
    check_native(error, denied, posix, EACCES);
    check(error.error().operation() == "system.os.read");
    check(files.calls == std::vector<std::string>{os_release});
    check_error(linux_os("unknown", source), unavailable);
}

void test_memory_and_time() {
    const auto mem = parse_meminfo("Irrelevant: x\nMemTotal:\t4 kB\nMemAvailable: 4 kB");
    check(mem && mem->total_bytes == 4096 && mem->available_bytes == 4096 &&
          mem->availability_method == MemoryAvailabilityMethod::estimated_without_swapping);
    const auto zero = parse_meminfo("MemTotal: 1 kB\nMemFree: 1 kB\nMemAvailable: 0 kB\n");
    check(zero && zero->available_bytes == 0);
    constexpr const char* malformed[] = {"MemTotal: 1 kB\nMemFree: 1 kB",
                                         "MemTotal: 1 kB\nMemAvailable: 2 kB",
                                         "MemTotal: 0 kB\nMemAvailable: 0 kB",
                                         "MemTotal: 4 kB\nMemAvailable: +1 kB",
                                         "MemTotal: 4 kB\nMemAvailable: -1 kB",
                                         "MemTotal: 4 kB\nMemAvailable: 1kB",
                                         "MemTotal: 4 kB\nMemAvailable: 1 KB",
                                         "MemTotal: 4 kB\nMemAvailable: 1 kB extra",
                                         "MemTotal: 4 kB\nMemAvailable: 1 kB\nMemAvailable: 1 kB",
                                         "MemTotal: 4 kB\nMemTotal: junk\nMemAvailable: 1 kB",
                                         "MemTotal: 18014398509481984 kB\nMemAvailable: 1 kB",
                                         "MemTotal: 18446744073709551616 kB\nMemAvailable: 1 kB"};
    for (const auto text : malformed) {
        check_error(parse_meminfo(text), unavailable);
    }
    check(linux_uptime(0, 0) == 0ms);
    check(linux_uptime(2, 999'999'999) == 2999ms);
    check_error(linux_uptime(-1, 0), unavailable);
    check_error(linux_uptime(1, -1), unavailable);
    check_error(linux_uptime(1, 1'000'000'000), unavailable);
    constexpr auto max = milliseconds::max().count();
    check(linux_uptime(max / 1000, (max % 1000) * 1'000'000) == milliseconds::max());
    check_error(linux_uptime(max / 1000, (max % 1000 + 1) * 1'000'000), unavailable);
    check_error(linux_uptime(max / 1000 + 1, 0), unavailable);
}

void test_topology() {
    SimulatedFiles files;
    auto reader = files.reader();
    auto cpu = linux_cpu(3, 0, reader);
    check(cpu && !cpu->physical_cores && !cpu->model && files.calls.size() == 1);
    files.files[online] = "12,2-3,9000,4294967294-4294967295\n";
    files.files[sibling_path(2)] = "0-3,9\n";
    files.files[sibling_path(3, false)] = "2-3\n";
    files.files[sibling_path(12)] = "12,9000";
    files.files[sibling_path(9000)] = "12,8999-9000\n";
    files.files[sibling_path(4294967294u)] = "4294967294\n";
    files.files[sibling_path(4294967295u)] = "4294967295";
    cpu = linux_cpu(6, 0, reader);
    check(cpu && cpu->online_logical_processors == 6 && cpu->physical_cores == 4u && !cpu->model);

    for (const auto text : {"2-3,3,12,9000", "0-4294967295", "4294967296", "5-3", "2,3,,12",
                            "2,3,12,9000,4294967294-4294967295\n\n"}) {
        SimulatedFiles malformed;
        malformed.files[online] = text;
        cpu = linux_cpu(6, 0, malformed.reader());
        check(cpu && !cpu->physical_cores && malformed.calls.size() == 1);
    }
    for (const auto text : {"12", "2,12,9000", "9000,9000", "9000-"}) {
        files.files[sibling_path(9000)] = text;
        cpu = linux_cpu(6, 0, reader);
        check(cpu && !cpu->physical_cores);
    }
    files.files.erase(sibling_path(9000));
    cpu = linux_cpu(6, 0, reader);
    check(cpu && !cpu->physical_cores);
    files.files[sibling_path(2)] = "12";
    files.files[sibling_path(9000, false)] = std::unexpected(EACCES);
    check_native(linux_cpu(6, 0, reader), denied, posix, EACCES);
    files.files[sibling_path(3)] = std::unexpected(EIO);
    check_native(linux_cpu(6, 0, reader), unavailable, posix, EIO);
    files.files[sibling_path(2)] = std::string(cpu_list_limit + 1, '1');
    auto excess = linux_cpu(6, 0, reader);
    check_error(excess, unavailable);
    check(!excess.error().native_error());

    files.calls.clear();
    cpu = linux_cpu(4097, 0, reader);
    check(cpu && cpu->online_logical_processors == 4097 && !cpu->physical_cores &&
          files.calls.empty());
    check_error(linux_cpu(0, 0, reader), unavailable);
    check_error(linux_cpu(-1, 0, reader), unavailable);
    check_error(linux_cpu(4294967296L, 0, reader), unavailable);
    check_native(linux_cpu(-1, ENOMEM, reader), exhausted, posix, ENOMEM);
    check_native(linux_cpu(-1, ENOSYS, reader), unsupported, posix, ENOSYS);

    SimulatedFiles boundary;
    boundary.files[online] = "0-4095";
    cpu = linux_cpu(4096, 0, boundary.reader());
    check(cpu && !cpu->physical_cores && boundary.calls.size() == 1 + 2 * 4096);

    std::size_t acquisitions = 0;
    const auto large_list = std::string(cpu_list_limit - 7, '0') + "0-4095\n";
    excess = linux_cpu(
        4096, 0, [&](const char* path, std::size_t limit, std::size_t& remaining) -> File {
            ++acquisitions;
            const auto text =
                std::string_view{path} == online ? "0-4095" : std::string_view{large_list};
            auto result = read_bounded(SimulatedBytes{text}, limit, remaining);
            if (!result) {
                return std::unexpected(std::move(result).error());
            }
            return std::move(*result);
        });
    check_error(excess, unavailable);
    check(!excess.error().native_error() && acquisitions == 257);
}

void test_context() {
    using NativeBits = std::uint32_t;
    auto original = posix_error(std::bit_cast<int>(NativeBits{0xF1234567}));
    check(original.try_set_operation("system.cpu.read"));
    check(original.try_set_message("Synthetic cause"));
    auto enriched = read_section(
        "system.os.read", [&]() -> Result<OsInfo> { return std::unexpected(std::move(original)); },
        validate_os);
    check_native(enriched, unavailable, posix, 0xF1234567);
    check(enriched.error().operation() == "system.cpu.read" &&
          enriched.error().message() == "Synthetic cause");

    auto allocation = read_section(
        "system.os.read", []() -> Result<OsInfo> { throw std::bad_alloc{}; }, validate_os);
    check_error(allocation, exhausted);
    check(allocation.error().operation() == "system.os.read" && !allocation.error().native_error());
}

} // namespace

int main() {
    std::cout << "Linux x64 synthetic inputs and simulated acquisition failures\n";
    test_text_and_files();
    test_os_release();
    test_memory_and_time();
    test_topology();
    test_context();
}
