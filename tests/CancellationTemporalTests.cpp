#include <ue/execution/Cancellation.hpp>
#include <ue/execution/Temporal.hpp>

#include <cstdlib>
#include <iostream>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::execution::CancellationAcknowledgement;
    using ue::execution::CancellationSource;
    using ue::execution::Deadline;
    using ue::execution::IsExpired;
    using ue::execution::MakeDeadline;
    using ue::execution::MonotonicClock;
    using ue::execution::MonotonicDuration;
    using ue::execution::OptionalDeadline;

    static_assert(!std::is_copy_constructible_v<CancellationSource>);
    static_assert(!std::is_copy_assignable_v<CancellationSource>);
    static_assert(std::is_nothrow_move_constructible_v<CancellationSource>);
    static_assert(std::is_nothrow_move_assignable_v<CancellationSource>);
    static_assert(!std::is_copy_constructible_v<CancellationAcknowledgement>);
    static_assert(!std::is_move_constructible_v<CancellationAcknowledgement>);
    static_assert(MonotonicClock::is_steady);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }
        return condition;
    }

    template <typename T> bool Invalid(const ue::TResult<T>& result)
    {
        return !result && result.error() == ue::make_error_code(ue::EErrorCode::InvalidState);
    }

    bool TestEmpty()
    {
        CancellationSource empty;
        CancellationAcknowledgement acknowledgement;
        const auto token = empty.GetToken();
        return Check(!empty.IsValid() && !token.stop_possible() && !token.stop_requested() &&
                         Invalid(empty.RequestStop()),
                     "Empty source does not own a stop state") &&
               Check(!acknowledgement.IsStopRequested() && !acknowledgement.IsAcknowledged() &&
                         Invalid(acknowledgement.Acknowledge()),
                     "Unavailable request cannot be acknowledged");
    }

    bool TestRequestAndAcknowledgement()
    {
        auto source = CancellationSource::Create();
        if (!Check(source && source->IsValid(), "Create cancellation source"))
        {
            return false;
        }

        const auto token = source->GetToken();
        const auto copied = token;
        CancellationAcknowledgement acknowledgement{copied};
        if (!Check(token.stop_possible() && !token.stop_requested() &&
                       !acknowledgement.IsAcknowledged() && Invalid(acknowledgement.Acknowledge()),
                   "Acknowledgement before request refused"))
        {
            return false;
        }

        const auto first = source->RequestStop();
        const auto repeated = source->RequestStop();
        if (!Check(first && *first && repeated && !*repeated && token.stop_requested() &&
                       copied.stop_requested() && acknowledgement.IsStopRequested() &&
                       !acknowledgement.IsAcknowledged(),
                   "Request is monotonic, idempotent and not acknowledgement"))
        {
            return false;
        }

        const auto accepted = acknowledgement.Acknowledge();
        const auto duplicate = acknowledgement.Acknowledge();
        return Check(accepted && *accepted && duplicate && !*duplicate &&
                         acknowledgement.IsAcknowledged(),
                     "Acknowledgement is explicit and monotonic");
    }

    bool TestLifetimeAndMoves()
    {
        std::stop_token unrequested;
        std::stop_token requested;
        {
            auto first = CancellationSource::Create();
            auto second = CancellationSource::Create();
            if (!Check(first && second, "Create independent stop states"))
            {
                return false;
            }

            unrequested = first->GetToken();
            requested = second->GetToken();
            CancellationSource moved{std::move(*second)};
            if (!Check(!second->IsValid() && Invalid(second->RequestStop()) && moved.IsValid() &&
                           requested.stop_possible(),
                       "Moving transfers source ownership"))
            {
                return false;
            }

            *first = std::move(moved);
            if (!Check(!moved.IsValid() && Invalid(moved.RequestStop()) &&
                           !unrequested.stop_possible() && !unrequested.stop_requested() &&
                           first->GetToken() == requested,
                       "Replacement releases old unrequested state"))
            {
                return false;
            }

            const auto sent = first->RequestStop();
            if (!Check(sent && *sent, "Request transferred state"))
            {
                return false;
            }
        }

        std::stop_token orphan;
        {
            auto source = CancellationSource::Create();
            if (!Check(source.has_value(), "Create unrequested source"))
            {
                return false;
            }
            orphan = source->GetToken();
        }

        CancellationAcknowledgement late{requested};
        const auto accepted = late.Acknowledge();
        return Check(!unrequested.stop_possible() && !unrequested.stop_requested() &&
                         !orphan.stop_possible() && !orphan.stop_requested(),
                     "Destroying an unrequested source does not cancel") &&
               Check(requested.stop_possible() && requested.stop_requested() && accepted &&
                         *accepted && late.IsAcknowledged(),
                     "Requested state survives source destruction");
    }

    bool TestStandardInteroperability()
    {
        std::stop_source native;
        CancellationAcknowledgement acknowledgement{native.get_token()};
        if (!Check(native.request_stop(), "Native source requests stop"))
        {
            return false;
        }
        const auto accepted = acknowledgement.Acknowledge();
        if (!Check(accepted && *accepted, "Acknowledge an external standard token"))
        {
            return false;
        }

        auto source = CancellationSource::Create();
        if (!Check(source.has_value(), "Create callback source"))
        {
            return false;
        }

        unsigned calls = 0;
        bool reentered = false;
        std::stop_callback callback{source->GetToken(), [&]() noexcept
                                    {
                                        ++calls;
                                        const auto repeated = source->RequestStop();
                                        reentered = repeated && !*repeated;
                                    }};
        const auto sent = source->RequestStop();
        const auto repeated = source->RequestStop();
        if (!Check(sent && *sent && repeated && !*repeated && reentered && calls == 1,
                   "Standard callback runs once and may request stop reentrantly"))
        {
            return false;
        }

        std::stop_callback late{source->GetToken(), [&]() noexcept { ++calls; }};
        return Check(calls == 2, "Late standard callback runs at registration");
    }

    bool TestDeadlines()
    {
        const MonotonicDuration tick{1};
        const Deadline epoch{};
        const auto zero = MakeDeadline(epoch, MonotonicDuration::zero());
        const auto positive = MakeDeadline(epoch, tick);
        const auto negative = MakeDeadline(epoch, -tick);
        if (!Check(zero && *zero == epoch && IsExpired(*zero, epoch) && positive &&
                       *positive == epoch + tick && !IsExpired(*positive, epoch) &&
                       IsExpired(*positive, *positive),
                   "Exact deadline boundary and nonnegative duration") ||
            !Check(!negative && negative.error() == std::errc::invalid_argument,
                   "Reject negative duration"))
        {
            return false;
        }

        const auto max = MakeDeadline(Deadline::max() - tick, tick);
        const auto maxZero = MakeDeadline(Deadline::max(), MonotonicDuration::zero());
        const auto overflow = MakeDeadline(Deadline::max(), tick);
        const auto low = MakeDeadline(Deadline::min(), MonotonicDuration::max());
        const auto wide = MakeDeadline(epoch, MonotonicDuration::max());
        const auto minimumDuration = MakeDeadline(epoch, MonotonicDuration::min());
        return Check(max && *max == Deadline::max() && maxZero && *maxZero == Deadline::max() &&
                         !overflow && overflow.error() == std::errc::value_too_large,
                     "Maximum representable deadline and overflow") &&
               Check(low && *low == Deadline::min() + MonotonicDuration::max() && wide &&
                         *wide == Deadline::max() && !minimumDuration &&
                         minimumDuration.error() == std::errc::invalid_argument,
                     "Extreme references and durations without unchecked subtraction") &&
               Check(!IsExpired(OptionalDeadline{}, Deadline::max()) &&
                         !IsExpired(OptionalDeadline{Deadline::max()}, epoch) &&
                         IsExpired(OptionalDeadline{Deadline::max()}, Deadline::max()) &&
                         IsExpired(epoch, epoch + tick),
                     "Absent deadline differs from maximum and expiration is inclusive");
    }
} // namespace

int main()
{
    if (!TestEmpty() || !TestRequestAndAcknowledgement() || !TestLifetimeAndMoves() ||
        !TestStandardInteroperability() || !TestDeadlines())
    {
        return EXIT_FAILURE;
    }
    std::cout << "CancellationSource: size=" << sizeof(CancellationSource)
              << ", alignment=" << alignof(CancellationSource) << " bytes\n";
    std::cout << "std::stop_token: size=" << sizeof(std::stop_token)
              << ", alignment=" << alignof(std::stop_token) << " bytes\n";
    std::cout << "CancellationAcknowledgement: size=" << sizeof(CancellationAcknowledgement)
              << ", alignment=" << alignof(CancellationAcknowledgement) << " bytes\n";
    std::cout << "Deadline: size=" << sizeof(Deadline) << ", alignment=" << alignof(Deadline)
              << " bytes\n";
    std::cout << "OptionalDeadline: size=" << sizeof(OptionalDeadline)
              << ", alignment=" << alignof(OptionalDeadline) << " bytes\n";
    std::cout << "All cancellation and temporal tests passed.\n";
    return EXIT_SUCCESS;
}
