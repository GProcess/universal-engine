#include <universal/version.hpp>

#include <expected>
#include <iostream>

// A compile-time probe for the C++23 error-handling baseline.
static_assert(std::expected<int, int>{42}.value() == 42);
static_assert(std::expected<int, int>{std::unexpected{7}}.error() == 7);

int main() {
    if (universal::version() != "0.0.1") {
        std::cerr << "Unexpected library version\n";
        return 1;
    }
    return 0;
}
