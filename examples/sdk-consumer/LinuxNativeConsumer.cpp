#include <ue/isolation/LinuxNative.hpp>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <source_location>
#include <stdexcept>
#include <type_traits>
#if defined(UE_LINUX_NATIVE_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace
{
    using namespace ue::isolation;
    using namespace ue::isolation::detail;

    template <typename Condition>
    void Check(const Condition& condition,
               std::source_location where = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Linux native preparation check failed at line " << where.line() << '\n';
            if constexpr (requires { condition.error().message(); })
                std::cerr << condition.error().message() << '\n';
            if constexpr (requires { condition.error().NativeCheck; })
                if (!condition)
                    std::cerr << "Native check: "
                              << (condition.error().NativeCheck ? condition.error().NativeCheck
                                                                : "-")
                              << ", " << condition.error().Error.message() << '\n';
            throw std::runtime_error("Linux native preparation check failed");
        }
    }

    bool Authorize(const SLinuxNativeRequest&, ELinuxNativePhase phase, void* context) noexcept
    {
        ++*static_cast<unsigned int*>(context);
        return phase == ELinuxNativePhase::InitialAuthority;
    }

    [[maybe_unused]] void Refusals()
    {
        SLinuxNativeRequest request{};
        unsigned int calls = 0;
        const SLinuxNativePolicy policy{&Authorize, &Authorize, &calls};
        const auto invalid = RunLinuxNative(request, policy);
        Check(!invalid && invalid.error().Phase == ELinuxNativePhase::Request);
        Check(calls == 0);

        request.Version = LinuxNativeProfileV1;
        request.Executable.push_back(std::byte{1});
        request.ArtifactSha256[0] = std::byte{1};
        request.EnvironmentRevision = 1;
        request.AddressSpaceBytes = 64U * 1024U * 1024U;
        request.CpuSeconds = 1;
        request.SupervisionMilliseconds = 1000;
        Check(ValidLinuxNativeRequest(request));
        const auto denied = RunLinuxNative(request, {});
        Check(!denied && denied.error().Phase == ELinuxNativePhase::InitialAuthority);
        for (const auto trust : {ESubjectTrust::Trusted, ESubjectTrust::Untrusted})
        {
            request.Trust = trust;
            const auto refused = RunLinuxNative(request, policy);
            Check(!refused && refused.error().Phase == ELinuxNativePhase::Preparation);
            Check(!refused.error().SubjectMayHaveRun && !refused.error().CleanupError);
#if !defined(__linux__) || !defined(__x86_64__)
            Check(refused.error().Error == std::errc::not_supported);
#endif
        }
        Check(calls == 4);
        request.AddressSpaceBytes = UINT64_MAX;
        Check(!ValidLinuxNativeRequest(request));
        request.AddressSpaceBytes = 64U * 1024U * 1024U;
        request.CpuSeconds = 0;
        Check(!ValidLinuxNativeRequest(request));
    }

#if defined(__linux__) && defined(__x86_64__)
    static_assert(!std::is_copy_constructible_v<LinuxImageDescriptor>);
    static_assert(std::is_nothrow_move_constructible_v<LinuxImageDescriptor>);

    LinuxImageDescriptor Bytes(std::span<const std::byte> bytes)
    {
        const auto descriptor = ::syscall(SYS_memfd_create, "ue-test", MFD_CLOEXEC);
        Check(descriptor >= 0);
        LinuxImageDescriptor file{static_cast<int>(descriptor)};
        Check(::write(file.Get(), bytes.data(), bytes.size()) ==
              static_cast<ssize_t>(bytes.size()));
        return file;
    }

    [[maybe_unused]] void NativePreparation()
    {
        const std::array abc{std::byte{0x61}, std::byte{0x62}, std::byte{0x63}};
        const auto vector = Bytes(abc);
        const auto digest = HashLinuxImage(vector.Get());
        Check(digest);
        constexpr char expected[] =
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        constexpr char digits[] = "0123456789abcdef";
        std::string hex;
        for (const auto byte : *digest)
        {
            const auto value = std::to_integer<unsigned int>(byte);
            hex.push_back(digits[value >> 4]);
            hex.push_back(digits[value & 15U]);
        }
        Check(hex == expected);

        // A structural ELF fixture only. It is never executed.
        std::array<std::byte, sizeof(Elf64_Ehdr) + 2 * sizeof(Elf64_Phdr) + 1> bytes{};
        Elf64_Ehdr header{};
        std::memcpy(header.e_ident, ELFMAG, SELFMAG);
        header.e_ident[EI_CLASS] = ELFCLASS64;
        header.e_ident[EI_DATA] = ELFDATA2LSB;
        header.e_ident[EI_VERSION] = EV_CURRENT;
        header.e_version = EV_CURRENT;
        header.e_type = ET_EXEC;
        header.e_machine = EM_X86_64;
        header.e_ehsize = sizeof(header);
        header.e_phoff = sizeof(header);
        header.e_phentsize = sizeof(Elf64_Phdr);
        header.e_phnum = 2;
        header.e_entry = 0x400000;
        Elf64_Phdr load{};
        load.p_type = PT_LOAD;
        load.p_flags = PF_R | PF_X;
        load.p_vaddr = header.e_entry;
        load.p_offset = bytes.size() - 1;
        load.p_filesz = 1;
        load.p_memsz = 1;
        Elf64_Phdr stack{};
        stack.p_type = PT_GNU_STACK;
        stack.p_flags = PF_R | PF_W;
        std::memcpy(bytes.data(), &header, sizeof(header));
        std::memcpy(bytes.data() + sizeof(header), &load, sizeof(load));
        std::memcpy(bytes.data() + sizeof(header) + sizeof(load), &stack, sizeof(stack));
        Check(ValidLinuxStaticImage(bytes));
        auto invalid = bytes;
        invalid[0] = std::byte{0};
        Check(!ValidLinuxStaticImage(invalid));
        load.p_type = PT_INTERP;
        std::memcpy(invalid.data(), bytes.data(), bytes.size());
        std::memcpy(invalid.data() + sizeof(header), &load, sizeof(load));
        Check(!ValidLinuxStaticImage(invalid));

        const auto source = Bytes(bytes);
        const auto identity = HashLinuxImage(source.Get());
        Check(identity);
        auto wrong = *identity;
        wrong[0] ^= std::byte{1};
        Check(!PrepareLinuxImage(bytes, wrong));
        auto prepared = PrepareLinuxImage(bytes, *identity);
        Check(prepared);
        Check(VerifyLinuxImage(prepared->Get(), bytes.size(), *identity));
        Check(!VerifyLinuxImage(prepared->Get(), bytes.size(), wrong));
        const auto fd = prepared->Get();
        Check(::pwrite(fd, bytes.data(), 1, 0) < 0 && errno == EPERM);
        Check(::ftruncate(fd, 1) < 0 && errno == EPERM);
        Check(::fchmod(fd, 0400) < 0 && errno == EPERM);
        auto owned = std::move(*prepared);
        Check(prepared->Get() == -1 && owned.Get() == fd);
        Check(VerifyLinuxImage(owned.Get(), bytes.size(), *identity));

        // The structural fixture is not executable. The native bootstrap
        // must reach the exact blocked exec notification, then be reaped
        // without ever allowing the kernel to continue it.
        SLinuxNativeRequest request{};
        request.Version = LinuxNativeProfileV1;
        request.Executable.assign(bytes.begin(), bytes.end());
        request.ArtifactSha256 = *identity;
        request.EnvironmentRevision = 1;
        request.AddressSpaceBytes = 64U * 1024U * 1024U;
        request.CpuSeconds = 1;
        request.SupervisionMilliseconds = 1000;
        unsigned int calls = 0;
        const auto denied = RunLinuxNative(request, {&Authorize, &Authorize, &calls});
        Check(!denied);
        if (denied.error().NativeCheck)
            std::cout << "Native bootstrap: " << denied.error().NativeCheck << ", "
                      << denied.error().Error.message() << '\n';
        Check(denied.error().Phase == ELinuxNativePhase::FinalAuthority);
        Check(calls == 3 && !denied.error().SubjectMayHaveRun && !denied.error().CleanupError);
        std::cout << "Native bootstrap notification and reaping: OK (refused authority)\n";
    }

    bool Allow(const SLinuxNativeRequest&, ELinuxNativePhase, void* context) noexcept
    {
        ++*static_cast<unsigned int*>(context);
        return true;
    }

    SLinuxNativeRequest FixtureRequest(const char* path)
    {
        const LinuxImageDescriptor source{::open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
        Check(source.Get() >= 0);
        struct stat information{};
        Check(::fstat(source.Get(), &information) == 0);
        Check(S_ISREG(information.st_mode) && information.st_size > 0 &&
              static_cast<std::uint64_t>(information.st_size) <= LinuxMaximumImageBytes);
        SLinuxNativeRequest request{};
        request.Version = LinuxNativeProfileV1;
        request.Executable.resize(static_cast<std::size_t>(information.st_size));
        std::size_t offset = 0;
        while (offset < request.Executable.size())
        {
            const auto count = ::read(source.Get(), request.Executable.data() + offset,
                                      request.Executable.size() - offset);
            if (count < 0 && errno == EINTR)
                continue;
            Check(count > 0);
            offset += static_cast<std::size_t>(count);
        }
        Check(ValidLinuxStaticImage(request.Executable));
        const auto digest = HashLinuxImage(source.Get());
        Check(digest);
        request.ArtifactSha256 = *digest;
        request.EnvironmentRevision = 1;
        request.AddressSpaceBytes = 64U * 1024U * 1024U;
        request.CpuSeconds = 5;
        request.SupervisionMilliseconds = 5000;
        return request;
    }

    void ExpectExit(const std::expected<SLinuxNativeReceipt, SLinuxNativeFailure>& result, int code)
    {
        Check(result);
        Check(result->ExitCode == code && result->Signal == 0 && !result->SupervisionExpired);
    }

    [[maybe_unused]] void NativeExecution(char** paths)
    {
        auto request = FixtureRequest(paths[0]);
        const LinuxImageDescriptor source{::open("/dev/null", O_RDONLY | O_CLOEXEC)};
        Check(source.Get() >= 0);
        const LinuxImageDescriptor sentinel{::fcntl(source.Get(), F_DUPFD, 200)};
        Check(sentinel.Get() == 200);
        unsigned int calls = 0;
        auto denied = RunLinuxNative(request, {&Authorize, &Authorize, &calls});
        Check(!denied && denied.error().Phase == ELinuxNativePhase::FinalAuthority &&
              !denied.error().SubjectMayHaveRun && !denied.error().CleanupError && calls == 3);
        calls = 0;
        ExpectExit(RunLinuxNative(request, {&Allow, &Allow, &calls}), 42);
        Check(calls == 4 && ::fcntl(sentinel.Get(), F_GETFD) >= 0);
        request = FixtureRequest(paths[1]);
        calls = 0;
        ExpectExit(RunLinuxNative(request, {&Allow, &Allow, &calls}), 99);
        Check(calls == 4);
        request.SupervisionMilliseconds = 100;
        calls = 0;
        const auto timeout = RunLinuxNative(request, {&Allow, &Allow, &calls});
        Check(timeout);
        Check(timeout->SupervisionExpired && timeout->Signal == SIGKILL && calls == 4);

        request = FixtureRequest(paths[2]);
        request.CpuSeconds = 1;
        request.SupervisionMilliseconds = 10000;
        calls = 0;
        const auto cpu = RunLinuxNative(request, {&Allow, &Allow, &calls});
        Check(cpu);
        Check(cpu->Signal == SIGKILL && !cpu->SupervisionExpired && calls == 4);

        request = FixtureRequest(paths[3]);
        request.AddressSpaceBytes = 256U * 1024U * 1024U;
        calls = 0;
        ExpectExit(RunLinuxNative(request, {&Allow, &Allow, &calls}), 77);
        Check(calls == 4);
        request.AddressSpaceBytes = 64U * 1024U * 1024U;
        calls = 0;
        const auto memory = RunLinuxNative(request, {&Allow, &Allow, &calls});
        Check(calls == 4);
        if (memory)
            Check(memory->Signal == SIGSEGV && !memory->SupervisionExpired);
        else
            Check(memory.error().Phase == ELinuxNativePhase::Wait &&
                  memory.error().Error == std::errc::not_enough_memory &&
                  !memory.error().CleanupError);
        std::cout << "Native Linux controlled execution, denial, timeout and limits: OK\n";
    }

#if defined(UE_LINUX_NATIVE_BENCHMARK) || defined(UE_LINUX_NATIVE_ALLOCATION_BENCHMARK)
    void Benchmarks(const char* fixture)
    {
        constexpr std::size_t Samples = 7;
        const auto request = FixtureRequest(fixture);
        auto run = [&](bool engine)
        {
            unsigned int calls = 0;
            const SLinuxNativePolicy policy{&Allow, &Allow, &calls};
            if (engine)
                ExpectExit(RunLinuxNative(request, policy), 42);
            else
            {
                Check(ValidLinuxNativeRequest(request));
                ExpectExit(RunLinuxNativeSnapshot(request, policy), 42);
            }
            Check(calls == 4);
        };
        run(false);
        run(true);
#if defined(UE_LINUX_NATIVE_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope tracking{control};
            void* allocation = ::operator new(1);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.Deallocations == 1);
        std::array<ue::benchmarks::SAllocationStats, 2> stats{};
#else
        std::array<double, Samples> direct{}, engine{};
#endif
        for (std::size_t index = 0; index < Samples; ++index)
        {
            for (std::size_t order = 0; order < 2; ++order)
            {
                const bool generic = (index + order) % 2 != 0;
#if defined(UE_LINUX_NATIVE_ALLOCATION_BENCHMARK)
                const ue::benchmarks::AllocationScope tracking{stats[generic ? 1 : 0]};
                run(generic);
#else
                const auto start = std::chrono::steady_clock::now();
                run(generic);
                auto& values = generic ? engine : direct;
                values[index] = std::chrono::duration<double, std::micro>(
                                    std::chrono::steady_clock::now() - start)
                                    .count();
#endif
            }
        }
#if defined(UE_LINUX_NATIVE_ALLOCATION_BENCHMARK)
        for (std::size_t index = 0; index < stats.size(); ++index)
        {
            const auto& item = stats[index];
            Check(item.Allocations == item.Deallocations);
            std::cout << (index ? "Engine" : "Direct") << " Linux native: " << Samples
                      << " executions, C++ allocations " << item.Allocations << ", bytes "
                      << item.RequestedBytes << ", releases " << item.Deallocations << '\n';
        }
#else
        std::sort(direct.begin(), direct.end());
        std::sort(engine.begin(), engine.end());
        std::cout << "Linux native median microseconds: direct " << direct[Samples / 2]
                  << ", engine " << engine[Samples / 2] << '\n';
#endif
    }
#endif
#endif
} // namespace

int main(int argc, char** argv)
{
    try
    {
#if defined(__linux__) && defined(__x86_64__)
        Check(argc == 5);
#if defined(UE_LINUX_NATIVE_BENCHMARK) || defined(UE_LINUX_NATIVE_ALLOCATION_BENCHMARK)
        Benchmarks(argv[1]);
#else
        Refusals();
        NativePreparation();
        NativeExecution(argv + 1);
#endif
#else
        (void)argv;
        Check(argc == 1);
        Refusals();
#endif
        std::cout << "Linux native profile consumer: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
