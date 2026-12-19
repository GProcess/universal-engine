#include <ue/Version.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/information/Identity.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::SVersion;

    using ue::contract::ContractDescriptor;

    using ue::information::ContractId;

    template <typename DescriptorType>
    concept CRvalueIdAccessible =
        requires(DescriptorType&& descriptor) { std::move(descriptor).Id(); };

    static_assert(!std::is_default_constructible_v<ContractDescriptor>);

    static_assert(std::is_copy_constructible_v<ContractDescriptor>);
    static_assert(std::is_nothrow_move_constructible_v<ContractDescriptor>);

    static_assert(!std::is_copy_assignable_v<ContractDescriptor>);
    static_assert(!std::is_move_assignable_v<ContractDescriptor>);

    static_assert(!std::is_constructible_v<ContractDescriptor, ContractId, SVersion>);

    static_assert(!CRvalueIdAccessible<ContractDescriptor>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool MatchesVersion(SVersion version, SVersion expected) noexcept
    {
        return version.Major == expected.Major && version.Minor == expected.Minor &&
               version.Patch == expected.Patch;
    }

    bool TestContractDescriptor()
    {
        auto id = ContractId::Parse("example.operation");

        if (!Check(id.has_value(), "Contract identity is valid"))
        {
            return false;
        }

        constexpr SVersion Version{1, 2, 3};

        const auto descriptor = ContractDescriptor::Create(*id, Version);

        if (!Check(descriptor.has_value(), "Contract descriptor is created"))
        {
            return false;
        }

        *id = ContractId{};

        return Check(descriptor->HasValue(), "Contract descriptor remains valid") &&
               Check(descriptor->Id().Text() == "example.operation",
                     "Contract descriptor owns its identity") &&
               Check(MatchesVersion(descriptor->Version(), Version),
                     "Contract descriptor preserves its version");
    }

    bool TestInvalidContractDescriptor()
    {
        const auto descriptor = ContractDescriptor::Create(ContractId{}, {1, 0, 0});

        return Check(!descriptor, "Empty contract identity is rejected") &&
               Check(descriptor.error() == std::make_error_code(std::errc::invalid_argument),
                     "Invalid contract descriptor reports invalid argument");
    }

    bool TestExplicitZeroVersion()
    {
        const auto id = ContractId::Parse("example.experimental");

        if (!Check(id.has_value(), "Experimental identity is valid"))
        {
            return false;
        }

        const auto descriptor = ContractDescriptor::Create(*id, {0, 0, 0});

        return Check(descriptor.has_value(), "Explicit zero version is accepted") &&
               Check(MatchesVersion(descriptor->Version(), {0, 0, 0}),
                     "Explicit zero version is preserved");
    }

    bool TestIndependentVersions()
    {
        const auto id = ContractId::Parse("example.operation");

        if (!Check(id.has_value(), "Contract identity is valid"))
        {
            return false;
        }

        const auto first = ContractDescriptor::Create(*id, {1, 0, 0});
        const auto second = ContractDescriptor::Create(*id, {2, 1, 0});

        if (!Check(first && second, "Multiple contract versions are supported"))
        {
            return false;
        }

        return Check(first->Id() == second->Id(), "Contract versions preserve the same identity") &&
               Check(MatchesVersion(first->Version(), {1, 0, 0}),
                     "First contract version is preserved") &&
               Check(MatchesVersion(second->Version(), {2, 1, 0}),
                     "Second contract version is preserved") &&
               Check(!MatchesVersion(first->Version(), second->Version()),
                     "Contract versions remain distinct");
    }

    bool TestIndependentIdentities()
    {
        const auto firstId = ContractId::Parse("example.first");
        const auto secondId = ContractId::Parse("example.second");

        if (!Check(firstId && secondId, "Contract identities are valid"))
        {
            return false;
        }

        const auto first = ContractDescriptor::Create(*firstId, {1, 0, 0});
        const auto second = ContractDescriptor::Create(*secondId, {1, 0, 0});

        if (!Check(first && second, "Independent descriptors are created"))
        {
            return false;
        }

        return Check(first->Id() != second->Id(),
                     "Equal versions do not merge contract identities") &&
               Check(MatchesVersion(first->Version(), second->Version()),
                     "Independent contracts may share a version");
    }

    bool TestDescriptorOwnership()
    {
        const auto id = ContractId::Parse("example.owned");

        if (!Check(id.has_value(), "Contract identity is valid"))
        {
            return false;
        }

        constexpr SVersion Version{3, 2, 1};

        auto descriptor = ContractDescriptor::Create(*id, Version);

        if (!Check(descriptor.has_value(), "Contract descriptor is created"))
        {
            return false;
        }

        auto copied = *descriptor;
        const auto transferred = std::move(copied);

        return Check(descriptor->HasValue(), "Copy preserves the original descriptor") &&
               Check(!copied.HasValue(), "Moved contract descriptor becomes empty") &&
               Check(transferred.HasValue(), "Transferred contract descriptor remains valid") &&
               Check(transferred.Id() == descriptor->Id(),
                     "Transfer preserves contract identity") &&
               Check(MatchesVersion(transferred.Version(), Version),
                     "Transfer preserves contract version");
    }
} // namespace

int main()
{
    const bool descriptorPassed = TestContractDescriptor();
    const bool invalidPassed = TestInvalidContractDescriptor();
    const bool zeroVersionPassed = TestExplicitZeroVersion();
    const bool versionsPassed = TestIndependentVersions();
    const bool identitiesPassed = TestIndependentIdentities();
    const bool ownershipPassed = TestDescriptorOwnership();

    std::cout << "ContractDescriptor: size=" << sizeof(ContractDescriptor)
              << ", alignment=" << alignof(ContractDescriptor) << " bytes\n";

    if (!descriptorPassed || !invalidPassed || !zeroVersionPassed || !versionsPassed ||
        !identitiesPassed || !ownershipPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All contract descriptor tests passed.\n";

    return EXIT_SUCCESS;
}
