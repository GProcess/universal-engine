#include <ue/execution/EventSource.hpp>
#include <ue/execution/ExecutionWorker.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <latch>
#include <limits>
#include <memory>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::execution::TEventSource;
    using Source = TEventSource<int>;
    using ue::execution::ExecutionWorker;

    struct SImmovable
    {
        SImmovable() = default;
        SImmovable(const SImmovable&) = delete;
        SImmovable(SImmovable&&) = delete;
    };

    static_assert(ue::execution::CEventPayload<SImmovable>);
    static_assert(!ue::execution::CEventPayload<void>);
    static_assert(!ue::execution::CEventPayload<int[]>);
    static_assert(!std::is_copy_constructible_v<Source>);
    static_assert(!std::is_move_constructible_v<Source>);
    static_assert(std::is_nothrow_copy_constructible_v<Source::Subscription>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }
        return condition;
    }

    template <typename T> bool IsError(const ue::TResult<T>& result, std::errc error)
    {
        return !result && result.error() == error;
    }

    template <typename T> bool Invalid(const ue::TResult<T>& result)
    {
        return !result && result.error() == ue::make_error_code(ue::EErrorCode::InvalidState);
    }

    bool TestIdentityAndBounds()
    {
        if (!Check(IsError(Source::Create(0, 1), std::errc::invalid_argument) &&
                       IsError(Source::Create(1, 0), std::errc::invalid_argument) &&
                       IsError(Source::Create(2, std::numeric_limits<std::size_t>::max()),
                               std::errc::value_too_large),
                   "Reject invalid capacities"))
        {
            return false;
        }
        auto source = Source::Create(1, 1);
        auto foreign = Source::Create(1, 1);
        if (!source || !foreign)
        {
            return false;
        }
        const auto event = std::make_shared<const int>(73);
        const auto zero = (*source)->TryPublish(event);
        const auto a = (*source)->Subscribe();
        const auto b = (*foreign)->Subscribe();
        int borrowed = 9;
        const Source::Event alias{Source::Event{}, &borrowed};
        if (!Check(
                zero && *zero == 0 && a && b &&
                    IsError((*source)->Subscribe(), std::errc::no_buffer_space) &&
                    IsError((*source)->TryPublish({}), std::errc::invalid_argument) &&
                    IsError((*source)->TryPublish(alias), std::errc::invalid_argument) &&
                    Invalid((*source)->TryReceive({})) && Invalid((*source)->TryReceive(*b)) &&
                    Invalid((*source)->Unsubscribe(*b)) &&
                    IsError((*source)->TryReceive(*a), std::errc::resource_unavailable_try_again),
                "No history, bounded subscriptions, owning payload and foreign identity"))
        {
            return false;
        }
        const auto published = (*source)->TryPublish(event);
        const auto retired = (*source)->Unsubscribe(*a);
        const auto fresh = (*source)->Subscribe();
        if (!Check(published && *published == 1 && retired && *retired == 1 && fresh &&
                       Invalid((*source)->TryReceive(*a)) && Invalid((*source)->Unsubscribe(*a)) &&
                       IsError((*source)->TryReceive(*fresh),
                               std::errc::resource_unavailable_try_again),
                   "Stale identity never addresses reused slot"))
        {
            return false;
        }
        const auto close = (*source)->Close();
        const auto again = (*source)->Close();
        return Check(close && *close && again && !*again &&
                         IsError((*source)->Subscribe(), std::errc::broken_pipe) &&
                         IsError((*source)->TryPublish(event), std::errc::broken_pipe) &&
                         IsError((*source)->TryReceive(*fresh), std::errc::broken_pipe) &&
                         (*source)->Unsubscribe(*fresh),
                     "Permanent close and explicit retirement");
    }

    bool TestAtomicFifo()
    {
        auto source = Source::Create(2, 2);
        if (!source)
        {
            return false;
        }
        const auto a = (*source)->Subscribe();
        const auto b = (*source)->Subscribe();
        if (!a || !b)
        {
            return false;
        }
        const auto one = std::make_shared<const int>(1);
        const auto two = std::make_shared<const int>(2);
        const auto three = std::make_shared<const int>(3);
        const auto p1 = (*source)->TryPublish(one);
        const auto p2 = (*source)->TryPublish(two);
        const auto a1 = (*source)->TryReceive(*a);
        const auto rejected = (*source)->TryPublish(three);
        const auto a2 = (*source)->TryReceive(*a);
        if (!Check(
                p1 && *p1 == 2 && p2 && *p2 == 2 && a1 && a1->get() == one.get() &&
                    IsError(rejected, std::errc::no_buffer_space) && a2 && a2->get() == two.get() &&
                    IsError((*source)->TryReceive(*a), std::errc::resource_unavailable_try_again),
                "Saturated subscriber rejects all admissions"))
        {
            return false;
        }
        const auto b1 = (*source)->TryReceive(*b);
        const auto p3 = (*source)->TryPublish(three);
        const auto closed = (*source)->Close();
        const auto b2 = (*source)->TryReceive(*b);
        const auto b3 = (*source)->TryReceive(*b);
        const auto a3 = (*source)->TryReceive(*a);
        return Check(b1 && b1->get() == one.get() && p3 && *p3 == 2 && closed && *closed && b2 &&
                         b2->get() == two.get() && b3 && b3->get() == three.get() && a3 &&
                         a3->get() == three.get() &&
                         IsError((*source)->TryReceive(*a), std::errc::broken_pipe),
                     "Wraparound, common FIFO and close/drain");
    }

    bool TestLifetime()
    {
        auto source = TEventSource<SImmovable>::Create(2, 1);
        if (!source)
        {
            return false;
        }
        const auto a = (*source)->Subscribe();
        const auto b = (*source)->Subscribe();
        if (!a || !b)
        {
            return false;
        }
        auto event = std::make_shared<const SImmovable>();
        std::weak_ptr<const SImmovable> observed = event;
        if (!(*source)->TryPublish(event))
        {
            return false;
        }
        event.reset();
        auto received = (*source)->TryReceive(*a);
        if (!received || !(*source)->Unsubscribe(*b))
        {
            return false;
        }
        source->reset();
        if (!Check(!observed.expired(), "Received payload outlives source and subscriptions"))
        {
            return false;
        }
        received->reset();
        if (!Check(observed.expired(), "Identity copies do not retain payload"))
        {
            return false;
        }
        bool reentered = false;
        bool allowReentry = false;
        auto other = Source::Create(1, 1);
        if (!other)
        {
            return false;
        }
        const auto sub = (*other)->Subscribe();
        if (!sub)
        {
            return false;
        }
        Source::Event custom{new int{8}, [&](const int* value) noexcept
                             {
                                 delete value;
                                 // Retirement must not hold the source mutex.
                                 if (allowReentry)
                                 {
                                     const auto result = (*other)->TryReceive(*sub);
                                     reentered = Invalid(result);
                                 }
                             }};
        if (!(*other)->TryPublish(custom))
        {
            custom.reset();
            return false;
        }
        custom.reset();
        allowReentry = true;
        const auto retired = (*other)->Unsubscribe(*sub);
        allowReentry = false;
        return Check(retired && *retired == 1 && reentered,
                     "Last payload deleter runs after retirement outside lock");
    }

    bool TestConcurrentOrder()
    {
        constexpr std::size_t Count = 32;
        auto source = Source::Create(2, Count * 2);
        if (!source)
        {
            return false;
        }
        const auto a = (*source)->Subscribe();
        const auto b = (*source)->Subscribe();
        if (!a || !b)
        {
            return false;
        }
        std::array<Source::Event, Count * 2> events{};
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            events[i] = std::make_shared<const int>(static_cast<int>(i));
        }
        std::latch start{1};
        bool left = false;
        bool right = false;
        auto publish = [&](std::size_t begin, bool& ok) noexcept
        {
            start.wait();
            ok = true;
            for (std::size_t i = begin; i < begin + Count; ++i)
            {
                const auto result = (*source)->TryPublish(events[i]);
                if (!result || *result != 2)
                {
                    ok = false;
                    return;
                }
            }
        };
        auto p = ExecutionWorker::Start([&](std::stop_token) noexcept { publish(0, left); });
        auto q = ExecutionWorker::Start([&](std::stop_token) noexcept { publish(Count, right); });
        start.count_down();
        if (!p || !q)
        {
            return false;
        }
        const auto jp = p->Join();
        const auto jq = q->Join();
        if (!jp || !jq || !left || !right)
        {
            return false;
        }
        std::array<int, Count * 2> first{};
        std::array<int, Count * 2> second{};
        std::latch receiveStart{1};
        auto receive = [&](const Source::Subscription& sub, auto& values, bool& ok) noexcept
        {
            receiveStart.wait();
            ok = true;
            for (auto& value : values)
            {
                const auto next = (*source)->TryReceive(sub);
                if (!next)
                {
                    ok = false;
                    return;
                }
                value = **next;
            }
        };
        left = false;
        right = false;
        auto r =
            ExecutionWorker::Start([&](std::stop_token) noexcept { receive(*a, first, left); });
        auto s =
            ExecutionWorker::Start([&](std::stop_token) noexcept { receive(*b, second, right); });
        receiveStart.count_down();
        if (!r || !s)
        {
            return false;
        }
        const auto jr = r->Join();
        const auto js = s->Join();
        std::array<bool, Count * 2> seen{};
        if (!jr || !js || !left || !right || first != second)
        {
            return false;
        }
        for (const auto value : first)
        {
            if (value < 0 || static_cast<std::size_t>(value) >= seen.size() ||
                seen[static_cast<std::size_t>(value)])
            {
                return false;
            }
            seen[static_cast<std::size_t>(value)] = true;
        }
        return Check(
            IsError((*source)->TryReceive(*a), std::errc::resource_unavailable_try_again) &&
                IsError((*source)->TryReceive(*b), std::errc::resource_unavailable_try_again),
            "Concurrent publishers give both subscribers the same complete order");
    }

    bool TestRetirementRace()
    {
        auto source = Source::Create(1, 1);
        if (!source)
        {
            return false;
        }
        const auto sub = (*source)->Subscribe();
        const auto event = std::make_shared<const int>(5);
        if (!sub)
        {
            return false;
        }
        ue::TResult<std::size_t> publication{0U};
        ue::TResult<std::size_t> retirement{0U};
        std::latch start{1};
        auto p = ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                start.wait();
                publication = (*source)->TryPublish(event);
            });
        auto r = ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                start.wait();
                retirement = (*source)->Unsubscribe(*sub);
            });
        start.count_down();
        if (!p || !r)
        {
            return false;
        }
        const auto jp = p->Join();
        const auto jr = r->Join();
        const auto fresh = (*source)->Subscribe();
        return Check(
            jp && jr && publication && retirement && *publication <= 1 &&
                *publication == *retirement && fresh && Invalid((*source)->TryReceive(*sub)) &&
                IsError((*source)->TryReceive(*fresh), std::errc::resource_unavailable_try_again),
            "Publish/retire linearization and no history in replacement");
    }

    bool TestCloseRace()
    {
        auto source = Source::Create(1, 1);
        if (!source)
        {
            return false;
        }
        const auto sub = (*source)->Subscribe();
        if (!sub)
        {
            return false;
        }
        const auto event = std::make_shared<const int>(11);
        ue::TResult<std::size_t> publication{0U};
        ue::TResult<bool> closure{false};
        std::latch start{1};
        auto p = ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                start.wait();
                publication = (*source)->TryPublish(event);
            });
        auto c = ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                start.wait();
                closure = (*source)->Close();
            });
        start.count_down();
        if (!p || !c)
        {
            return false;
        }
        const auto jp = p->Join();
        const auto jc = c->Join();
        if (!jp || !jc || !closure || !*closure)
        {
            return false;
        }
        if (publication)
        {
            const auto received = (*source)->TryReceive(*sub);
            if (*publication != 1 || !received || received->get() != event.get())
            {
                return false;
            }
        }
        else if (!IsError(publication, std::errc::broken_pipe))
        {
            return false;
        }
        return Check(IsError((*source)->TryReceive(*sub), std::errc::broken_pipe),
                     "Close race preserves any admitted event and rejects later publication");
    }
} // namespace

int main()
{
    if (!TestIdentityAndBounds() || !TestAtomicFifo() || !TestLifetime() ||
        !TestConcurrentOrder() || !TestRetirementRace() || !TestCloseRace())
    {
        return EXIT_FAILURE;
    }
    std::cout << "Event source: OK\n";
    return EXIT_SUCCESS;
}
