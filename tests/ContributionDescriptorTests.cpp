#include <ue/Version.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/information/Identity.hpp>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::SVersion;
    using ue::contributions::ContributionDescriptor;
    using ue::information::ContributionId;
    using ue::information::ContributionKindId;
    using ue::information::ExtensionId;

    template <typename DescriptorType>
    concept CRvalueIdAccessible =
        requires(DescriptorType&& descriptor) { std::move(descriptor).Id(); };

    template <typename DescriptorType>
    concept CRvalueKindAccessible =
        requires(DescriptorType&& descriptor) { std::move(descriptor).Kind(); };

    template <typename DescriptorType>
    concept CRvalueOriginAccessible =
        requires(DescriptorType&& descriptor) { std::move(descriptor).Origin(); };

    static_assert(!std::is_default_constructible_v<ContributionDescriptor>);
    static_assert(std::is_copy_constructible_v<ContributionDescriptor>);
    static_assert(std::is_nothrow_move_constructible_v<ContributionDescriptor>);
    static_assert(!std::is_copy_assignable_v<ContributionDescriptor>);
    static_assert(!std::is_move_assignable_v<ContributionDescriptor>);
    static_assert(!std::is_constructible_v<ContributionDescriptor, ContributionId, SVersion,
                                           ContributionKindId, std::optional<ExtensionId>>);
    static_assert(!CRvalueIdAccessible<ContributionDescriptor>);
    static_assert(!CRvalueKindAccessible<ContributionDescriptor>);
    static_assert(!CRvalueOriginAccessible<ContributionDescriptor>);

    template <typename DescriptorType>
    concept CUncheckedConstruction = requires {
        DescriptorType({}, ContributionId{}, SVersion{}, ContributionKindId{},
                       std::optional<ExtensionId>{});
    };

    static_assert(!CUncheckedConstruction<ContributionDescriptor>);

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

    bool TestDirectDescription()
    {
        const auto id = ContributionId::Parse("example.resize.cpu").value();
        const auto kind = ContributionKindId::Parse("example.behavior").value();

        const auto descriptor = ContributionDescriptor::Create(id, {2, 1, 0}, kind);

        return Check(descriptor.has_value(), "Direct contribution is accepted") &&
               Check(descriptor->HasValue(), "Description is valid") &&
               Check(descriptor->Id() == id && descriptor->Kind() == kind,
                     "Identity and kind are preserved") &&
               Check(MatchesVersion(descriptor->Version(), {2, 1, 0}),
                     "Contribution version is preserved") &&
               Check(!descriptor->Origin(), "Origin is not mandatory");
    }

    bool TestDeclaredOrigin()
    {
        const auto id = ContributionId::Parse("example.resize.cpu").value();
        const auto kind = ContributionKindId::Parse("example.behavior").value();
        const auto origin = ExtensionId::Parse("example.image_extension").value();

        const auto descriptor =
            ContributionDescriptor::Create(id, {1, 0, 0}, kind, std::optional{origin});

        return Check(descriptor.has_value(), "Declared origin is accepted") &&
               Check(descriptor->Origin().has_value(), "Declared origin is present") &&
               Check(*descriptor->Origin() == origin, "Declared origin is preserved");
    }

    bool TestInvalidDescription()
    {
        const auto id = ContributionId::Parse("example.resize.cpu").value();
        const auto kind = ContributionKindId::Parse("example.behavior").value();
        constexpr SVersion Version{1, 0, 0};

        const auto missingId = ContributionDescriptor::Create({}, Version, kind);
        const auto missingKind = ContributionDescriptor::Create(id, Version, {});
        const auto invalidOrigin =
            ContributionDescriptor::Create(id, Version, kind, std::optional{ExtensionId{}});

        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(!missingId && missingId.error() == invalid, "Empty identity is rejected") &&
               Check(!missingKind && missingKind.error() == invalid, "Empty kind is rejected") &&
               Check(!invalidOrigin && invalidOrigin.error() == invalid,
                     "Present but empty origin is rejected");
    }

    bool TestIndependentMetadata()
    {
        const auto id = ContributionId::Parse("example.resize.cpu").value();
        const auto otherId = ContributionId::Parse("example.resize.gpu").value();
        const auto kind = ContributionKindId::Parse("example.behavior").value();
        const auto customKind = ContributionKindId::Parse("consumer.custom.mechanism").value();

        const auto first = ContributionDescriptor::Create(id, {1, 0, 0}, kind).value();
        const auto second = ContributionDescriptor::Create(id, {2, 0, 0}, customKind).value();
        const auto third = ContributionDescriptor::Create(otherId, {1, 0, 0}, kind).value();

        return Check(first.Id() == second.Id(), "Multiple versions may share an identity") &&
               Check(!MatchesVersion(first.Version(), second.Version()),
                     "Contribution versions remain distinct") &&
               Check(second.Kind() == customKind && first.Kind() != second.Kind(),
                     "Open kind identity does not require engine registration") &&
               Check(first.Id() != third.Id() && first.Kind() == third.Kind(),
                     "Independent identities may share a kind");
    }

    bool TestBoundaryVersions()
    {
        const auto id = ContributionId::Parse("example.experimental").value();
        const auto kind = ContributionKindId::Parse("example.behavior").value();
        constexpr auto Maximum = std::numeric_limits<std::uint32_t>::max();

        const auto zero = ContributionDescriptor::Create(id, {0, 0, 0}, kind);
        const auto maximum = ContributionDescriptor::Create(id, {Maximum, Maximum, Maximum}, kind);

        return Check(zero && MatchesVersion(zero->Version(), {0, 0, 0}),
                     "Explicit zero version is supported") &&
               Check(maximum && MatchesVersion(maximum->Version(), {Maximum, Maximum, Maximum}),
                     "Full version component range is supported");
    }

    bool TestDescriptionOwnership()
    {
        auto id = ContributionId::Parse("example.owned").value();
        auto kind = ContributionKindId::Parse("example.custom_kind").value();
        auto origin = ExtensionId::Parse("example.owning_extension").value();

        const auto original =
            ContributionDescriptor::Create(id, {3, 2, 1}, kind, std::optional{origin}).value();

        id = ContributionId{};
        kind = ContributionKindId{};
        origin = ExtensionId{};

        if (!Check(original.HasValue() && original.Id().Text() == "example.owned" &&
                       original.Kind().Text() == "example.custom_kind" && original.Origin() &&
                       original.Origin()->Text() == "example.owning_extension",
                   "Description owns all supplied identities"))
        {
            return false;
        }

        auto copied = original;
        const auto transferred = std::move(copied);

        return Check(original.HasValue(), "Copy preserves the original") &&
               Check(!copied.HasValue() && !copied.Id().HasValue() && !copied.Kind().HasValue() &&
                         !copied.Origin(),
                     "Moved-from description is invalid with no declared origin") &&
               Check(transferred.HasValue() && transferred.Id() == original.Id() &&
                         transferred.Kind() == original.Kind() &&
                         transferred.Origin() == original.Origin() &&
                         MatchesVersion(transferred.Version(), original.Version()),
                     "Move preserves all description metadata");
    }

    bool TestOriginMoveStates()
    {
        const auto id = ContributionId::Parse("example.move").value();
        const auto kind = ContributionKindId::Parse("example.behavior").value();

        constexpr SVersion Version{4, 2, 1};

        const std::array origins{
            std::optional<ExtensionId>{}, std::optional{ExtensionId::Parse("a.b").value()},
            std::optional{ExtensionId::Parse("example.long_extension_origin").value()}};

        for (const auto& origin : origins)
        {
            auto created = ContributionDescriptor::Create(id, Version, kind, origin);

            if (!Check(created && created->Origin() == origin, "Factory preserves optional origin"))
            {
                return false;
            }

            auto first = std::move(*created);
            const auto second = std::move(first);

            if (!Check(!created->HasValue() && !created->Origin() && !first.HasValue() &&
                           !first.Origin() && !created->Id().HasValue() &&
                           !created->Kind().HasValue() && !first.Id().HasValue() &&
                           !first.Kind().HasValue() && second.HasValue() && second.Id() == id &&
                           second.Kind() == kind && second.Origin() == origin &&
                           MatchesVersion(second.Version(), Version),
                       "Repeated transfer preserves origin and invalidates source"))
            {
                return false;
            }
        }

        return true;
    }
} // namespace

int main()
{
    const std::array results{TestDirectDescription(),  TestDeclaredOrigin(),
                             TestInvalidDescription(), TestIndependentMetadata(),
                             TestBoundaryVersions(),   TestDescriptionOwnership(),
                             TestOriginMoveStates()};

    std::cout << "ContributionDescriptor: size=" << sizeof(ContributionDescriptor)
              << ", alignment=" << alignof(ContributionDescriptor) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contribution descriptor tests passed.\n";

    return EXIT_SUCCESS;
}
