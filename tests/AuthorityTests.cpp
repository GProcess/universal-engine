#include <ue/authority/FileReadAccess.hpp>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::authority::FileReadAccess;
    using ue::authority::GrantFileRead;

    constexpr std::string_view FixtureContent = "Universal Engine";

    static_assert(std::is_default_constructible_v<FileReadAccess>);
    static_assert(std::is_move_constructible_v<FileReadAccess>);
    static_assert(std::is_move_assignable_v<FileReadAccess>);

    static_assert(!std::is_copy_constructible_v<FileReadAccess>);
    static_assert(!std::is_copy_assignable_v<FileReadAccess>);

    static_assert(!std::is_constructible_v<FileReadAccess, std::filesystem::path>);

    static_assert(!std::is_constructible_v<FileReadAccess, std::ifstream>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType> bool IsDenied(const ue::TResult<ValueType>& result)
    {
        return !result && result.error() == std::errc::permission_denied;
    }

    bool TestNoAuthority()
    {
        FileReadAccess access;

        std::array<char, 3> buffer{'#', '#', '#'};

        const auto original = buffer;

        const auto read = access.Read(buffer);
        const auto emptyRead = access.Read(std::span<char>{});
        const auto closed = access.Close();

        return Check(!access.IsValid(), "Default access has no authority") &&
               Check(IsDenied(read), "Reading without authority is denied") &&
               Check(buffer == original, "Denied reading preserves the destination") &&
               Check(IsDenied(emptyRead), "Empty destination does not bypass authorization") &&
               Check(IsDenied(closed), "Closing absent access is denied");
    }

    bool TestGrantedRead(const std::filesystem::path& path)
    {
        auto access = GrantFileRead(path);

        if (!Check(access.has_value() && access->IsValid(),
                   "Trusted grant establishes valid access"))
        {
            return false;
        }

        const auto empty = access->Read(std::span<char>{});

        if (!Check(empty.has_value() && *empty == 0, "Authorized empty read succeeds"))
        {
            return false;
        }

        std::array<char, FixtureContent.size() + 2> buffer{};

        buffer.fill('#');

        const auto read = access->Read(buffer);

        if (!Check(read.has_value() && *read == FixtureContent.size(),
                   "Authorized partial read succeeds") ||
            !Check(std::string_view{buffer.data(), *read} == FixtureContent &&
                       buffer[FixtureContent.size()] == '#' && buffer.back() == '#',
                   "Authorized read preserves content and unused storage"))
        {
            return false;
        }

        const auto beforeEnd = buffer;

        const auto end = access->Read(buffer);

        if (!Check(end.has_value() && *end == 0 && access->IsValid(),
                   "EOF does not withdraw authority") ||
            !Check(buffer == beforeEnd, "Reading at EOF preserves the destination"))
        {
            return false;
        }

        const auto closed = access->Close();

        if (!Check(closed.has_value() && !access->IsValid(),
                   "Successful closure withdraws held access"))
        {
            return false;
        }

        const auto beforeDenied = buffer;

        const auto denied = access->Read(buffer);
        const auto emptyDenied = access->Read(std::span<char>{});
        const auto repeatedClose = access->Close();

        return Check(IsDenied(denied), "Reading after closure is denied") &&
               Check(buffer == beforeDenied, "Closed access cannot modify the destination") &&
               Check(IsDenied(emptyDenied), "Closed access rejects empty reads") &&
               Check(IsDenied(repeatedClose), "Repeated closure of invalid access is denied");
    }

    bool TestAuthorityTransfer(const std::filesystem::path& path,
                               const std::filesystem::path& replacementPath)
    {
        auto source = GrantFileRead(path);
        auto destination = GrantFileRead(replacementPath);

        if (!Check(source.has_value() && source->IsValid() && destination.has_value() &&
                       destination->IsValid(),
                   "Independent trusted grants establish valid access"))
        {
            return false;
        }

        std::array<char, 1> replacementBuffer{};

        const auto replacementRead = destination->Read(replacementBuffer);

        if (!Check(replacementRead.has_value() && *replacementRead == 1,
                   "Destination initially reads the replacement resource") ||
            !Check(replacementBuffer.front() == 'R',
                   "Destination initially owns a distinct resource"))
        {
            return false;
        }

        auto owner = std::move(*source);

        if (!Check(owner.IsValid() && !source->IsValid(), "Move construction transfers authority"))
        {
            return false;
        }

        std::array<char, 1> buffer{'#'};

        const auto deniedSource = source->Read(buffer);

        if (!Check(IsDenied(deniedSource) && buffer.front() == '#',
                   "Original holder cannot exercise transferred authority"))
        {
            return false;
        }

        const auto first = owner.Read(buffer);

        if (!Check(first.has_value() && *first == 1 && buffer.front() == FixtureContent[0],
                   "New holder can exercise transferred authority"))
        {
            return false;
        }

        *destination = std::move(owner);

        if (!Check(destination->IsValid() && !owner.IsValid(),
                   "Move assignment transfers existing authority"))
        {
            return false;
        }

        buffer.front() = '#';

        const auto deniedOwner = owner.Read(buffer);

        if (!Check(IsDenied(deniedOwner) && buffer.front() == '#',
                   "Move-assigned source no longer has authority"))
        {
            return false;
        }

        const auto second = destination->Read(buffer);

        if (!Check(second.has_value() && *second == 1 && buffer.front() == FixtureContent[1],
                   "Authority transfer preserves the stream position"))
        {
            return false;
        }

        const auto closed = destination->Close();

        return Check(closed.has_value() && !destination->IsValid(),
                     "Transferred authority can be explicitly released");
    }

    bool TestEmptyAuthorityReplacement(const std::filesystem::path& path)
    {
        auto access = GrantFileRead(path);

        if (!Check(access.has_value() && access->IsValid(),
                   "Initial authority acquisition succeeds"))
        {
            return false;
        }

        FileReadAccess empty;

        *access = std::move(empty);

        if (!Check(access.has_value(),
                   "Replacing the contained authority preserves the result state") ||
            !Check(!access->IsValid(), "Replacement by empty authority invalidates access") ||
            !Check(!empty.IsValid(), "Empty source remains invalid"))
        {
            return false;
        }

        std::array<char, 3> buffer{'#', '#', '#'};
        const auto original = buffer;

        const auto read = access->Read(buffer);
        const auto closed = access->Close();

        return Check(IsDenied(read), "Replaced authority cannot read the previous resource") &&
               Check(buffer == original, "Denied read preserves the destination") &&
               Check(IsDenied(closed), "Replaced authority cannot close an absent resource");
    }

    bool TestInvalidGrant(const std::filesystem::path& path)
    {
        const auto empty = GrantFileRead(std::filesystem::path{});

        auto invalidNative = path.native();

        invalidNative.push_back(std::filesystem::path::value_type{});

        invalidNative.append(path.native());

        const auto embeddedNull = GrantFileRead(std::filesystem::path{invalidNative});

        const auto unavailable = GrantFileRead(path / "missing-child");

        return Check(!empty && empty.error() == std::errc::invalid_argument,
                     "Empty path is rejected") &&
               Check(!embeddedNull && embeddedNull.error() == std::errc::invalid_argument,
                     "Embedded null is rejected before file acquisition") &&
               Check(!unavailable && unavailable.error() == std::errc::io_error,
                     "Failed acquisition does not produce authority");
    }
} // namespace

int main(int argc, char* argv[])
{
    if (argc != 3)
    {
        std::cerr << "Expected two authority fixture paths.\n";

        return EXIT_FAILURE;
    }

    const std::filesystem::path path{argv[1]};
    const std::filesystem::path replacementPath{argv[2]};

    const bool absentPassed = TestNoAuthority();
    const bool grantedPassed = TestGrantedRead(path);
    const bool transferPassed = TestAuthorityTransfer(path, replacementPath);
    const bool replacementPassed = TestEmptyAuthorityReplacement(path);
    const bool invalidPassed = TestInvalidGrant(path);

    std::cout << "FileReadAccess: size=" << sizeof(FileReadAccess)
              << ", alignment=" << alignof(FileReadAccess) << " bytes\n";

    std::cout << "TResult<FileReadAccess>: size=" << sizeof(ue::TResult<FileReadAccess>)
              << ", alignment=" << alignof(ue::TResult<FileReadAccess>) << " bytes\n";

    if (!absentPassed || !grantedPassed || !transferPassed || !replacementPassed || !invalidPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All authority tests passed.\n";

    return EXIT_SUCCESS;
}
