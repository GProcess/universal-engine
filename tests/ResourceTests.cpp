#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <array>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <iostream>
#include <memory>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
    constexpr std::string_view FixtureContent = "Universal Engine";

    class ReleaseProbe final
    {
    public:
        explicit ReleaseProbe(int& destructionCount) noexcept : DestructionCount_(destructionCount)
        {
        }

        ReleaseProbe(const ReleaseProbe&) = delete;
        ReleaseProbe& operator=(const ReleaseProbe&) = delete;

        ~ReleaseProbe() noexcept
        {
            ++DestructionCount_;
        }

    private:
        int& DestructionCount_;
    };

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool TestBorrowedBuffer()
    {
        std::array<int, 3> buffer{1, 2, 3};
        std::span<int> view{buffer};

        if (!Check(view.size() == buffer.size(), "Borrowed view preserves the sequence size") ||
            !Check(view.data() == buffer.data(), "Borrowed view references the original storage"))
        {
            return false;
        }

        auto& first = view.front();
        first = 42;

        if (!Check(buffer.front() == 42, "Borrowed reference modifies the original value"))
        {
            return false;
        }

        buffer.back() = 84;

        return Check(view.back() == 84, "Borrowed view observes changes to the original storage");
    }

    bool TestExclusiveOwnership()
    {
        int destructionCount = 0;

        {
            auto owner = std::make_unique<ReleaseProbe>(destructionCount);

            const auto* address = owner.get();

            auto moved = std::move(owner);

            if (!Check(!owner, "Ownership transfer empties the source") ||
                !Check(moved.get() == address, "Ownership transfer preserves resource identity") ||
                !Check(destructionCount == 0, "Ownership transfer does not destroy the resource"))
            {
                return false;
            }

            moved.reset();

            if (!Check(!moved, "Explicit release empties the owner") ||
                !Check(destructionCount == 1,
                       "Explicit release destroys the resource exactly once"))
            {
                return false;
            }

            const auto scopeOwner = std::make_unique<ReleaseProbe>(destructionCount);

            if (!Check(scopeOwner != nullptr, "Scoped resource acquisition succeeds"))
            {
                return false;
            }
        }

        return Check(destructionCount == 2,
                     "Scope exit releases the remaining resource exactly once");
    }

    bool TestSharedOwnership()
    {
        std::weak_ptr<int> observer;

        {
            auto owner = std::make_shared<int>(42);

            observer = owner;

            auto secondOwner = owner;

            owner.reset();

            if (!Check(!observer.expired(), "Resource survives release of one owner") ||
                !Check(*secondOwner == 42, "Remaining owner retains access"))
            {
                return false;
            }

            const auto acquired = observer.lock();

            if (!Check(acquired && *acquired == 42,
                       "Weak observation can acquire live shared ownership"))
            {
                return false;
            }

            secondOwner.reset();

            if (!Check(!observer.expired(), "Acquired ownership maintains resource lifetime"))
            {
                return false;
            }
        }

        return Check(observer.expired(), "Resource expires after the final owner is destroyed") &&
               Check(!observer.lock(), "Expired observation cannot acquire ownership");
    }

    [[nodiscard]] ue::TResult<std::ifstream> OpenFixture(const char* path)
    {
        std::ifstream file{path, std::ios::binary};

        if (!file.is_open())
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return ue::TResult<std::ifstream>{std::move(file)};
    }

    [[nodiscard]] ue::TResult<void> ReadFixture(std::ifstream& file,
                                                std::span<char, FixtureContent.size()> buffer)
    {
        if (!file.is_open())
        {
            return std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));
        }

        if (!file.read(buffer.data(), static_cast<std::streamsize>(buffer.size())))
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return {};
    }

    bool TestNativeFileResource(const char* path)
    {
        auto opened = OpenFixture(path);

        if (!Check(opened.has_value(), "File acquisition succeeds"))
        {
            return false;
        }

        if (!Check(opened->is_open(), "Successful result owns an open file"))
        {
            return false;
        }

        auto file = std::move(*opened);

        if (!Check(file.is_open(), "Transferred file remains open") ||
            !Check(opened.has_value() && !opened->is_open(),
                   "Moved-from result retains its state without an open file"))
        {
            return false;
        }

        std::array<char, FixtureContent.size()> buffer{};

        const auto read = ReadFixture(file, std::span{buffer});

        if (!Check(read.has_value(), "Borrowed file and buffer support native reading") ||
            !Check(std::string_view{buffer.data(), buffer.size()} == FixtureContent,
                   "Read operation preserves the expected content"))
        {
            return false;
        }

        const auto incompleteRead = ReadFixture(file, std::span{buffer});

        if (!Check(!incompleteRead && incompleteRead.error() == std::errc::io_error,
                   "Incomplete read produces an explicit failure"))
        {
            return false;
        }

        file.clear();
        file.close();

        if (!Check(!file.is_open(), "Explicit close releases the file association") ||
            !Check(!file.fail(), "Explicit close reports no failure"))
        {
            return false;
        }

        const auto closedRead = ReadFixture(file, std::span{buffer});

        return Check(!closedRead &&
                         closedRead.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Reading a closed resource is rejected");
    }

    template <typename ValueType> void PrintLayout(std::string_view name)
    {
        std::cout << name << ": size=" << sizeof(ValueType) << ", alignment=" << alignof(ValueType)
                  << " bytes\n";
    }
} // namespace

int main(int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "Expected a resource fixture path.\n";

        return EXIT_FAILURE;
    }

    const bool borrowPassed = TestBorrowedBuffer();
    const bool exclusivePassed = TestExclusiveOwnership();
    const bool sharedPassed = TestSharedOwnership();
    const bool filePassed = TestNativeFileResource(argv[1]);

    PrintLayout<int*>("int*");
    PrintLayout<std::unique_ptr<int>>("unique_ptr<int>");
    PrintLayout<std::shared_ptr<int>>("shared_ptr<int>");
    PrintLayout<std::weak_ptr<int>>("weak_ptr<int>");
    PrintLayout<std::span<int>>("span<int>");
    PrintLayout<std::span<int, 3>>("span<int, 3>");
    PrintLayout<std::ifstream>("ifstream");
    PrintLayout<ue::TResult<std::ifstream>>("TResult<ifstream>");

    if (!borrowPassed || !exclusivePassed || !sharedPassed || !filePassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All resource tests passed.\n";

    return EXIT_SUCCESS;
}
