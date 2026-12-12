#include "runtime_time.hpp"

namespace universal::runtime_detail {

Clock::time_point now() noexcept {
    return Clock::now();
}

} // namespace universal::runtime_detail
