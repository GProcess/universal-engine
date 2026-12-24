#include "PointFixture.hpp"

#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace
{
    namespace ex = ue::examples::points;
    namespace ext = ue::extension;
    using ue::contributions::EContributionAvailability;
    constexpr auto Available = EContributionAvailability::Available;
    constexpr auto Unavailable = EContributionAvailability::Unavailable;

    static_assert(!std::is_copy_constructible_v<ext::PointCatalog>);
    static_assert(!std::is_move_constructible_v<ext::PointCatalog>);
    static_assert(!std::is_default_constructible_v<ext::PointBinding>);

    void Require(bool value, const char* message)
    {
        if (!value)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename T, typename Error> bool Failed(const ue::TResult<T>& result, Error error)
    {
        return !result && result.error() == error;
    }

    ue::TResult<std::weak_ordering>
    PreferFirst(const ue::contributions::SContributionRegistration& a,
                const ue::contributions::SContributionRegistration& b)
    {
        return b.Contribution.Descriptor().Id() <=> a.Contribution.Descriptor().Id();
    }

    void TestSelection()
    {
        ex::SFixture f;
        ext::PointCatalog catalog{{2, 4}};
        Require(Failed(catalog.RegisterPoint(std::cref(f.Point), nullptr),
                       std::errc::permission_denied),
                "Missing registration authority");
        Require(!catalog.RegisterPoint(std::cref(f.Point), ex::Deny), "Denied registration");
        const auto first = catalog.RegisterPoint(std::cref(f.Point), ex::Allow).value();
        const auto second = catalog.RegisterPoint(std::cref(f.Another), ex::Allow).value();
        Require(Failed(catalog.RegisterPoint(std::cref(f.Point), ex::Allow),
                       ue::EErrorCode::AlreadyExists),
                "Duplicate point");
        Require(!catalog.FindPoint(f.Point.Id, {2, 0, 0}), "Exact version required");
        const ext::SPointDefinition nextVersion{
            f.Point.Id, {2, 0, 0}, f.Point.Owner, f.Point.Contract};
        ext::PointCatalog versions{{2, 1}};
        const auto v1 = versions.RegisterPoint(std::cref(f.Point), ex::Allow).value();
        const auto v2 = versions.RegisterPoint(std::cref(nextVersion), ex::Allow).value();
        versions.Associate(v2, f.First.Contribution, Available, ex::Allow).value();
        Require(versions.Discover(v1)->empty() && versions.Discover(v2)->size() == 1,
                "Point versions are independent");
        Require(catalog.FindPoint(f.Point.Id, f.Point.Version).has_value(), "Point discovery");
        Require(!catalog.Associate(first, f.Other.Contribution, Available, ex::Allow),
                "Distinct contract facets refused");
        Require(!catalog.Associate(first, f.First.Contribution, Available, ex::Deny),
                "Denied association");
        catalog.Associate(first, f.First.Contribution, Available, ex::Allow).value();
        catalog.Associate(first, f.Second.Contribution, Available, ex::Allow).value();
        catalog.Associate(second, f.First.Contribution, Available, ex::Allow).value();
        Require(Failed(catalog.Associate(first, f.First.Contribution, Available, ex::Allow),
                       ue::EErrorCode::AlreadyExists),
                "Duplicate association");
        Require(catalog.Discover(first)->size() == 2 && catalog.Discover(second)->size() == 1,
                "Scoped membership");
        unsigned int calls = 0;
        f.First.State.Calls = &calls;
        f.Second.State.Calls = &calls;
        Require(Failed(catalog.ResolveAutomatic(first), ue::EErrorCode::Ambiguous),
                "Automatic ambiguity");
        auto preferred = catalog.ResolveAutomatic(first, {}, nullptr, PreferFirst).value();
        const auto selected =
            catalog.Resolve(first, f.First.Descriptor.Id(), f.First.Descriptor.Version()).value();
        Require(calls == 0, "Discovery and resolution do not execute");
        auto result = catalog.Invoke(preferred, ex::Allow, f.First.Endpoint, f.Inputs,
                                     ex::SFixture::InvocationPolicy);
        Require(result && ex::seq::HasAnswer(result->Arguments(), 21) && calls == 1,
                "Preferred native consumption");
        Require(!catalog.Invoke(selected, nullptr, f.First.Endpoint, f.Inputs,
                                ex::SFixture::InvocationPolicy) &&
                    !catalog.Invoke(selected, ex::Deny, f.First.Endpoint, f.Inputs,
                                    ex::SFixture::InvocationPolicy) &&
                    !catalog.Invoke(selected, ex::Allow, f.Second.Endpoint, f.Inputs,
                                    ex::SFixture::InvocationPolicy) &&
                    !catalog.Invoke(selected, ex::Allow, f.First.Endpoint, f.Inputs),
                "Independent point and native admission, exact endpoint");
        Require(calls == 1, "Denied consumption has no effects");
        catalog
            .SetAvailability(first, f.First.Descriptor.Id(), f.First.Descriptor.Version(),
                             Unavailable, ex::Allow)
            .value();
        Require(!catalog.Invoke(selected, ex::Allow, f.First.Endpoint, f.Inputs,
                                ex::SFixture::InvocationPolicy) &&
                    !catalog.Resolve(first, f.First.Descriptor.Id(), f.First.Descriptor.Version()),
                "Current availability rechecked");
        Require(catalog.Discover(first, {.Availability = Available})->size() == 1,
                "Availability filter");
        catalog
            .SetAvailability(first, f.First.Descriptor.Id(), f.First.Descriptor.Version(),
                             Available, ex::Allow)
            .value();
        Require(!catalog.WithdrawPoint(first, ex::Allow), "Dependent association blocks removal");
        Require(!catalog.WithdrawAssociation(first, f.First.Descriptor.Id(),
                                             f.First.Descriptor.Version(), ex::Deny),
                "Denied withdrawal");
        catalog
            .WithdrawAssociation(first, f.First.Descriptor.Id(), f.First.Descriptor.Version(),
                                 ex::Allow)
            .value();
        catalog.Associate(first, f.First.Contribution, Available, ex::Allow).value();
        Require(!catalog.Invoke(selected, ex::Allow, f.First.Endpoint, f.Inputs,
                                ex::SFixture::InvocationPolicy),
                "Retired binding never revived");
        const auto fresh =
            catalog.Resolve(first, f.First.Descriptor.Id(), f.First.Descriptor.Version()).value();
        Require(catalog
                    .Invoke(fresh, ex::Allow, f.First.Endpoint, f.Inputs,
                            ex::SFixture::InvocationPolicy)
                    .has_value(),
                "Fresh binding");
        catalog
            .WithdrawAssociation(first, f.First.Descriptor.Id(), f.First.Descriptor.Version(),
                                 ex::Allow)
            .value();
        catalog
            .WithdrawAssociation(first, f.Second.Descriptor.Id(), f.Second.Descriptor.Version(),
                                 ex::Allow)
            .value();
        Require(!catalog.WithdrawPoint(first, ex::Deny), "Denied point withdrawal");
        catalog.WithdrawPoint(first, ex::Allow).value();
        const auto replacement = catalog.RegisterPoint(std::cref(f.Point), ex::Allow).value();
        Require(!catalog.Discover(first) && catalog.Discover(replacement)->empty() &&
                    catalog.Discover(second)->size() == 1,
                "Point generation and unrelated membership");
        Require(ex::seq::HasAnswer(result->Arguments(), 21), "Owned result survives withdrawal");
    }

    void TestBoundaries()
    {
        ex::SFixture f;
        ext::PointCatalog zero{{0, 0}};
        Require(
            Failed(zero.RegisterPoint(std::cref(f.Point), ex::Allow), std::errc::value_too_large),
            "Zero capacity");
        ext::PointCatalog catalog{{1, 1}};
        const auto handle = catalog.RegisterPoint(std::cref(f.Point), ex::Allow).value();
        Require(Failed(catalog.RegisterPoint(std::cref(f.Another), ex::Allow),
                       std::errc::value_too_large),
                "Point capacity");
        Require(!catalog.Associate(handle, f.First.Contribution,
                                   static_cast<EContributionAvailability>(99), ex::Allow),
                "Invalid availability");
        catalog.Associate(handle, f.First.Contribution, Available, ex::Allow).value();
        Require(Failed(catalog.Associate(handle, f.Second.Contribution, Available, ex::Allow),
                       std::errc::value_too_large),
                "Association capacity");
        const auto binding =
            catalog.Resolve(handle, f.First.Descriptor.Id(), f.First.Descriptor.Version()).value();
        ext::PointCatalog foreign{{1, 1}};
        const auto other = foreign.RegisterPoint(std::cref(f.Point), ex::Allow).value();
        foreign.Associate(other, f.First.Contribution, Available, ex::Allow).value();
        Require(!foreign.Discover(handle) &&
                    !foreign.Invoke(binding, ex::Allow, f.First.Endpoint, f.Inputs,
                                    ex::SFixture::InvocationPolicy),
                "Foreign scope refused");
        bool entered = false;
        catalog
            .Consume<void>(
                binding, ex::Allow,
                [&](const ue::contributions::ContributionBinding&) -> ue::TResult<void>
                {
                    entered = true;
                    Require(
                        Failed(catalog.WithdrawAssociation(handle, f.First.Descriptor.Id(),
                                                           f.First.Descriptor.Version(), ex::Allow),
                               std::errc::device_or_resource_busy),
                        "Reentrant mutation refused");
                    Require(!catalog.ResolveAutomatic(handle), "Reentrant resolution refused");
                    return {};
                })
            .value();
        Require(entered, "Typed adapter executed");
        try
        {
            catalog
                .Consume<void>(
                    binding, ex::Allow,
                    [](const ue::contributions::ContributionBinding&) -> ue::TResult<void>
                    { throw std::runtime_error("callback"); })
                .value();
            Require(false, "Callback exception expected");
        }
        catch (const std::runtime_error& error)
        {
            Require(std::string_view{error.what()} == "callback", "Original exception preserved");
        }
        Require(catalog.ResolveAutomatic(handle).has_value(), "Guard released after exception");
        std::optional<ext::PointBinding> stale;
        {
            ex::SFixture retired;
            ext::PointCatalog temporary{{1, 1}};
            const auto token = temporary.RegisterPoint(std::cref(retired.Point), ex::Allow).value();
            temporary.Associate(token, retired.First.Contribution, Available, ex::Allow).value();
            stale.emplace(temporary.ResolveAutomatic(token).value());
        }
        Require(!catalog.Invoke(*stale, ex::Allow, f.First.Endpoint, f.Inputs,
                                ex::SFixture::InvocationPolicy),
                "Destroyed scope token refused");
    }
} // namespace

int main()
{
    try
    {
        TestSelection();
        TestBoundaries();
        std::cout << "Custom extension point tests passed.\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
