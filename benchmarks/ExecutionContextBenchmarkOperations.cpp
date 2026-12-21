#include "ExecutionContextBenchmarkOperations.hpp"

#include <ue/foundation/Result.hpp>

#include <expected>
#include <memory>
#include <system_error>

namespace ue::benchmarks
{
    namespace
    {
        struct SNativeContext
        {
            information::ValueView Information;
            authority::AuthorityScopeView Authority;
        };

        std::uint64_t Observe(information::ValueView information,
                              authority::AuthorityScopeView authority, const SContextInput& input,
                              authority::AuthorityScopeView expected) noexcept
        {
            const auto* value = information.TryGet<int>();
            if (value == nullptr || value != input.Information.TryGet<int>() ||
                authority.data() != expected.data() || authority.size() != expected.size())
            {
                return 0;
            }
            return static_cast<std::uint64_t>(*value) + authority.size();
        }

        TResult<SNativeContext> Select(const SContextInput& input) noexcept
        {
            for (const auto& candidate : input.Selected)
            {
                bool found = false;
                for (const auto& held : input.Parent)
                {
                    if (std::addressof(candidate.get()) == std::addressof(held.get()))
                    {
                        found = true;
                        break;
                    }
                }
                if (!found)
                {
                    return std::unexpected(std::make_error_code(std::errc::permission_denied));
                }
            }
            return SNativeContext{input.Information, input.Selected};
        }

        std::uint64_t ObserveError(const std::error_code& error) noexcept
        {
            return error == std::make_error_code(std::errc::permission_denied) ? 1U : 0U;
        }
    } // namespace

    std::uint64_t NativeForward(const SContextInput& input) noexcept
    {
        return Observe(input.Information, input.Parent, input, input.Parent);
    }

    std::uint64_t ContextForward(const SContextInput& input) noexcept
    {
        const execution::ExecutionContextView context{input.Information, input.Parent};
        return Observe(context.Information(), context.Authority(), input, input.Parent);
    }

    std::uint64_t NativeRestrict(const SContextInput& input) noexcept
    {
        const auto child = Select(input);
        if (!child)
        {
            return ObserveError(child.error());
        }
        return Observe(child->Information, child->Authority, input, input.Selected);
    }

    std::uint64_t ContextRestrict(const SContextInput& input) noexcept
    {
        const execution::ExecutionContextView context{input.Information, input.Parent};
        const auto child = context.Restrict(input.Selected, input.Information);
        if (!child)
        {
            return ObserveError(child.error());
        }
        return Observe(child->Information(), child->Authority(), input, input.Selected);
    }
} // namespace ue::benchmarks
