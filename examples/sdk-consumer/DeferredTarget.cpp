#include "DeferredFixture.hpp"

#include <stdexcept>

namespace ue::examples::deferred
{
    TResult<void> TargetOperation(information::ValueView state,
                                  contract::ArgumentSequenceView inputs,
                                  invocation::InvocationOutputWriter& writer)
    {
        const auto* data = state.TryGet<STargetState>();
        if (data == nullptr)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        auto& current = const_cast<STargetState&>(*data);
        ++current.Calls;
        current.Thread = std::this_thread::get_id();
        if (current.Mode == ETargetMode::Fail)
            return std::unexpected(std::make_error_code(std::errc::io_error));
        if (current.Mode == ETargetMode::Throw)
            throw std::runtime_error("target exception");
        if (current.Mode == ETargetMode::Stop && current.Stop)
            current.Stop->request_stop();
        if (current.Mode == ETargetMode::WaitDeadline && current.Deadline)
        {
            std::mutex mutex;
            std::unique_lock lock{mutex};
            std::condition_variable cv;
            (void)cv.wait_until(lock, *current.Deadline, [] { return false; });
        }
        if (current.Mode == ETargetMode::Reenter && current.Catalog && current.Point)
        {
            const auto nested = current.Catalog->ResolveAutomatic(*current.Point);
            current.ReentryRefused = !nested && nested.error() == std::errc::device_or_resource_busy;
        }
        const seq::SState arithmetic{current.Representation, false};
        return seq::Arithmetic(information::ValueView::Borrow(arithmetic), inputs, writer);
    }
} // namespace ue::examples::deferred
