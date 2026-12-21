#include <ue/execution/ExecutionContextView.hpp>

#include <array>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::authority::AuthorityGrant;
    using ue::authority::AuthorityScopeView;
    using ue::execution::ExecutionContextView;
    using ue::information::ValueView;

    static_assert(std::is_nothrow_default_constructible_v<ExecutionContextView>);
    static_assert(std::is_trivially_copyable_v<ExecutionContextView>);
    static_assert(
        std::is_nothrow_constructible_v<ExecutionContextView, ValueView, AuthorityScopeView>);
    static_assert(noexcept(std::declval<const ExecutionContextView&>().Information()));
    static_assert(noexcept(std::declval<const ExecutionContextView&>().Authority()));
    static_assert(noexcept(std::declval<const ExecutionContextView&>().Restrict({})));

    struct SMetadata
    {
        int Correlation;
    };

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool TestContext()
    {
        const ExecutionContextView empty;
        const SMetadata metadata{42};
        const SMetadata other{73};
        const AuthorityGrant first;
        const AuthorityGrant second;
        const AuthorityGrant foreign;
        const std::array parentScope{std::cref(first), std::cref(second)};
        const std::array firstScope{std::cref(first)};
        const std::array reverseScope{std::cref(second), std::cref(first)};
        const std::array repeatedScope{std::cref(first), std::cref(first)};
        const std::array foreignFirst{std::cref(foreign), std::cref(first)};
        const std::array foreignLast{std::cref(first), std::cref(foreign)};
        const std::array foreignOnly{std::cref(foreign)};
        const ExecutionContextView parent{ValueView::Borrow(metadata), parentScope};
        const auto copied = parent;
        const auto child = parent.Restrict(firstScope, ValueView::Borrow(other));
        const auto noInformation = parent.Restrict(parentScope);
        const auto noAuthority = parent.Restrict({}, parent.Information());
        const auto reversed = parent.Restrict(reverseScope);
        const auto repeated = parent.Restrict(repeatedScope);
        const auto emptyChild = empty.Restrict({});

        if (!Check(!empty.Information().HasValue() && empty.Authority().empty(),
                   "Default context is empty") ||
            !Check(copied.Information().TryGet<SMetadata>() == &metadata &&
                       copied.Information().TryGet<int>() == nullptr &&
                       copied.Authority().data() == parentScope.data() &&
                       copied.Authority().size() == parentScope.size(),
                   "Copy preserves exact borrows and native type checks") ||
            !Check(child && child->Information().TryGet<SMetadata>() == &other &&
                       child->Authority().data() == firstScope.data() &&
                       child->Authority().size() == 1 && !child->Authority()[0].get().HasValue(),
                   "Explicit metadata replacement and exact subset without eligibility claim") ||
            !Check(noInformation && !noInformation->Information().HasValue() &&
                       noInformation->Authority().size() == 2,
                   "Information is not implicitly inherited") ||
            !Check(noAuthority && noAuthority->Authority().empty() &&
                       noAuthority->Information().TryGet<SMetadata>() == &metadata,
                   "Metadata does not create authority") ||
            !Check(reversed && reversed->Authority().data() == reverseScope.data() &&
                       reversed->Authority().size() == 2 && repeated &&
                       repeated->Authority().data() == repeatedScope.data() &&
                       repeated->Authority().size() == 2,
                   "Reordered and repeated references are accepted") ||
            !Check(emptyChild && emptyChild->Authority().empty() &&
                       !emptyChild->Information().HasValue(),
                   "Empty parent permits an empty child"))
        {
            return false;
        }

        for (const auto scope : {AuthorityScopeView{foreignFirst}, AuthorityScopeView{foreignLast},
                                 AuthorityScopeView{foreignOnly}})
        {
            const auto refused = parent.Restrict(scope);
            if (!Check(!refused && refused.error() == std::errc::permission_denied,
                       "Any foreign object denies the whole selection"))
            {
                return false;
            }
        }

        const auto widened = child->Restrict(parentScope);
        const auto fromEmpty = empty.Restrict(firstScope);
        const auto grandchild = child->Restrict(firstScope, child->Information());

        return Check(!widened && widened.error() == std::errc::permission_denied && !fromEmpty &&
                         fromEmpty.error() == std::errc::permission_denied,
                     "Nested and empty contexts cannot widen authority") &&
               Check(grandchild && grandchild->Information().TryGet<SMetadata>() == &other &&
                         grandchild->Authority().data() == firstScope.data() &&
                         parent.Information().TryGet<SMetadata>() == &metadata &&
                         parent.Authority().data() == parentScope.data() &&
                         parent.Authority().size() == 2,
                     "Explicit nested forwarding preserves parent");
    }
} // namespace

int main()
{
    if (!TestContext())
    {
        return EXIT_FAILURE;
    }

    std::cout << "ExecutionContextView: size=" << sizeof(ExecutionContextView)
              << ", alignment=" << alignof(ExecutionContextView) << " bytes\n";
    std::cout << "All execution context tests passed.\n";
    return EXIT_SUCCESS;
}
