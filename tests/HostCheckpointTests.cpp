#include "../app/host/CheckpointRecord.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <source_location>
#include <string_view>

namespace
{
    namespace fs = std::filesystem;
    using namespace ue::host;
    using namespace ue::host::checkpoint;
    using Action = ECheckpointAction;
    using Boundary = ECheckpointBoundary;

    void Check(bool success, std::source_location where = std::source_location::current())
    {
        if (!success)
        {
            std::fprintf(stderr, "Checkpoint test failed at line %u\n",
                         static_cast<unsigned>(where.line()));
            std::exit(1);
        }
    }

    fs::path Directory;
    Boundary Fault{};
    bool Crash = false;

    bool Trace(Boundary point)
    {
        std::fprintf(stderr, "Checkpoint boundary %d completed\n", static_cast<int>(point));
        return true;
    }

    bool Interrupt(Boundary reached)
    {
        if (reached != Fault)
            return true;
        if (Crash)
            std::_Exit(42);
        return false;
    }

    bool Compete(Boundary point)
    {
        if (point == Boundary::Locked || point == Boundary::Validated ||
            point == Boundary::Completed || point == Boundary::Verified)
        {
            Check(!RunCheckpoint(Action::Inspect, Directory));
            Check(!RunCheckpoint(Action::Resume, Directory, 1));
        }
        return true;
    }

    void Save(const Record& bytes, std::size_t count = 40, bool extra = false)
    {
        std::ofstream out{Directory / "progress.bin", std::ios::binary};
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(count));
        if (extra)
            out.put('x');
        out.close();
        Check(out.good());
    }

    Record Load()
    {
        Record bytes{};
        std::ifstream in{Directory / "progress.bin", std::ios::binary};
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        Check(in.good() && in.peek() == std::char_traits<char>::eof());
        return bytes;
    }

    // One observer, one synchronous operation, no logging inside the measured intervals.
    using Clock = std::chrono::steady_clock;
    std::array<Clock::time_point, 9> Marks{};
    std::size_t Seen = 0;

    bool Observe(Boundary point)
    {
        if (Seen >= Marks.size() || static_cast<std::size_t>(point) != Seen)
            return false;
        Marks[Seen++] = Clock::now();
        return true;
    }

    void MeasureProgress()
    {
        Check(fs::is_empty(Directory));
        Check(RunCheckpoint(Action::Initialize, Directory).has_value());
        const auto ns = [](Clock::duration value)
        { return std::chrono::duration_cast<std::chrono::nanoseconds>(value).count(); };
        for (std::uint32_t generation = 1; generation <= CheckCount; ++generation)
        {
            Seen = 0;
            const auto start = Clock::now();
            const auto result = RunCheckpoint(Action::Resume, Directory, generation, Observe);
            const auto saved = Clock::now();
            Check(result && result->Next == generation && Seen == Marks.size());
            const auto begin = Clock::now();
            const auto bytes = Encode(*result);
            const auto encoded = Clock::now();
            Check(bytes == Load());
            const auto recover = Clock::now();
            const auto restored = RunCheckpoint(Action::Inspect, Directory);
            const auto end = Clock::now();
            Check(restored && restored->Generation == generation + 1 && Encode(*restored) == bytes);
            std::cout << ns(saved - start) << ' ' << ns(encoded - begin);
            for (std::size_t i = 1; i < Seen; ++i)
                std::cout << ' ' << ns(Marks[i] - Marks[i - 1]);
            std::cout << ' ' << ns(end - recover) << '\n';
        }
    }

    void RefuseAll()
    {
        Check(!RunCheckpoint(Action::Initialize, Directory));
        Check(!RunCheckpoint(Action::Inspect, Directory));
        Check(!RunCheckpoint(Action::Resume, Directory, 1));
    }

    void Fixtures()
    {
        // Independent little-endian fixture with a precomputed CRC-32.
        constexpr Record legacy{85, 69, 67, 80, 1, 0, 0, 0, 1, 0,  0,   0,  1, 0,
                                0,  0,  64, 0,  0, 0, 8, 0, 0, 0,  2,   0,  0, 0,
                                0,  0,  0,  0,  0, 0, 0, 0, 6, 34, 109, 158};
        static_assert(Decode(legacy)->Generation == 3);
        Save(legacy);
        const auto old = RunCheckpoint(Action::Inspect, Directory);
        Check(old && old->Schema == 1 && old->Next == 2 && Load() == legacy);
        Check(!RunCheckpoint(Action::Resume, Directory, 2) && Load() == legacy);
        const auto migrated = RunCheckpoint(Action::Resume, Directory, 3);
        Check(migrated && migrated->Next == 3 && migrated->Generation == 4 &&
              migrated->Schema == 2 && Load() == Encode(*migrated));

        constexpr auto valid = Encode({2, 0, 1});
        for (std::size_t length = 0; length < valid.size(); ++length)
        {
            Save(valid, length);
            RefuseAll();
            Check(fs::file_size(Directory / "progress.bin") == length);
        }
        Save(valid, valid.size(), true);
        RefuseAll();
        for (std::size_t i = 0; i < valid.size(); ++i)
        {
            auto damaged = valid;
            damaged[i] ^= 1U;
            Check(!Decode(damaged));
        }
        for (std::size_t offset = 0; offset < 36; offset += 4)
        {
            auto wrong = valid;
            Put(wrong, offset, 0xffffffffU);
            Put(wrong, 36, Checksum(wrong));
            Save(wrong);
            RefuseAll();
            Check(Load() == wrong);
        }
        auto badLegacy = legacy;
        Put(badLegacy, 28, 1);
        Put(badLegacy, 36, Checksum(badLegacy));
        Check(!Decode(badLegacy));
    }

    void Files()
    {
        const auto state = Directory / "progress.bin";
        const auto stage = Directory / "progress.tmp";
        const auto other = Directory / "other";
        Save(Encode({2, 0, 1}));
        fs::create_hard_link(state, other);
        RefuseAll();
        fs::remove(other);
        fs::create_directory(stage);
        RefuseAll();
        fs::remove(stage);
        fs::rename(state, other);
        fs::create_directory(state);
        RefuseAll();
        fs::remove(state);
#ifndef _WIN32
        fs::create_symlink(other, state);
        RefuseAll();
        fs::remove(state);
        fs::create_symlink(state, stage);
        RefuseAll();
        fs::remove(stage);
        fs::create_directory_symlink(Directory, Directory / "loop");
        Check(!RunCheckpoint(Action::Initialize, Directory / "loop"));
        fs::remove(Directory / "loop");
        fs::permissions(Directory, fs::perms::others_write, fs::perm_options::add);
        Check(!RunCheckpoint(Action::Initialize, Directory));
        fs::permissions(Directory, fs::perms::owner_all);
#endif
        fs::rename(other, state);
    }

    void Failures()
    {
        const auto stage = Directory / "progress.tmp";
        const auto initial = Encode({2, 0, 1});
        const auto advanced = Encode({2, 1, 2});
        for (auto point : {Boundary::Locked, Boundary::Validated, Boundary::Completed,
                           Boundary::Created, Boundary::Written, Boundary::Flushed,
                           Boundary::Replaced, Boundary::Synchronized, Boundary::Verified})
        {
            Save(initial);
            Fault = point;
            const auto response = RunCheckpoint(Action::Resume, Directory, 1, Interrupt);
            const bool replaced = point >= Boundary::Replaced;
            Check(!response && response.error() == (replaced ? ECheckpointError::Unconfirmed
                                                             : ECheckpointError::Refused));
            Check(Load() == (replaced ? advanced : initial));
            if (point >= Boundary::Created && !replaced)
            {
                RefuseAll();
                Check(fs::remove(stage));
            }
            Check(RunCheckpoint(Action::Inspect, Directory).has_value());
        }
    }
} // namespace

int main(int argc, char* argv[])
{
    using namespace ue::host;
    Check(argc == 2 || argc == 3);
    Directory = fs::path{argv[1]};
    if (argc == 3)
    {
        const std::string_view index{argv[2]};
        if (index == "measure")
        {
            MeasureProgress();
            return 0;
        }
        Check(index.size() == 1 && index[0] >= '0' && index[0] <= '8');
        Fault = static_cast<Boundary>(index[0] - '0');
        Crash = true;
        static_cast<void>(RunCheckpoint(Action::Resume, Directory, 1, Interrupt));
        return 1;
    }

    Check(!RunCheckpoint(Action::Initialize, "."));
    Check(!RunCheckpoint(Action::Initialize, Directory / ".."));
    Check(!RunCheckpoint(Action::Inspect, Directory));
    Check(!RunCheckpoint(Action::Resume, Directory, 1));
    Check(!RunCheckpoint(Action::Resume, Directory));
    Check(!RunCheckpoint(Action::Initialize, Directory, 1));
    Check(fs::is_empty(Directory));
    Check(RunCheckpoint(Action::Initialize, Directory, 0, Trace).has_value());
#ifdef _WIN32
    const auto lock = Directory / "progress.lock";
    const auto alias = Directory / "alias";
    Check(fs::file_size(lock) == 0);
    fs::create_hard_link(lock, alias);
    RefuseAll();
    fs::remove(alias);
    fs::rename(lock, alias);
    Check(!RunCheckpoint(Action::Inspect, Directory));
    Check(!RunCheckpoint(Action::Resume, Directory, 1));
    Check(!fs::exists(lock));
    fs::rename(alias, lock);
#endif
    Check(!RunCheckpoint(Action::Initialize, Directory));
    Check(!RunCheckpoint(Action::Resume, Directory, 2));
    Check(RunCheckpoint(Action::Resume, Directory, 1, Compete).has_value());
    Check(!RunCheckpoint(Action::Resume, Directory, 1));
    Fixtures();
    Files();
    Failures();
    return 0;
}
