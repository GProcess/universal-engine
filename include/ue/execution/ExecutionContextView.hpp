#pragma once

#include <ue/authority/AuthorityGrant.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/ValueView.hpp>

#include <expected>
#include <memory>
#include <system_error>

namespace ue::execution
{
    // Non-owning synchronous view. Borrowed objects and scope arrays must remain
    // alive and stable; concurrent access requires applicable external synchronization.
    class ExecutionContextView final
    {
    public:
        ExecutionContextView() noexcept = default;

        ExecutionContextView(information::ValueView information,
                             authority::AuthorityScopeView authority) noexcept
            : Information_(information), Authority_(authority)
        {
        }

        [[nodiscard]] information::ValueView Information() const noexcept
        {
            return Information_;
        }

        [[nodiscard]] authority::AuthorityScopeView Authority() const noexcept
        {
            return Authority_;
        }

        // Structural selection only: current eligibility is checked by existing
        // authority gates. Information is explicitly selected, not inherited.
        [[nodiscard]] TResult<ExecutionContextView>
        Restrict(authority::AuthorityScopeView selected,
                 information::ValueView information = {}) const noexcept
        {
            for (const auto& candidate : selected)
            {
                bool found = false;
                for (const auto& held : Authority_)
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

            return ExecutionContextView{information, selected};
        }

    private:
        information::ValueView Information_;
        authority::AuthorityScopeView Authority_;
    };
} // namespace ue::execution
