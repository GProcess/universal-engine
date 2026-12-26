#include "../app/host/Configuration.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const std::string_view input(reinterpret_cast<const char*>(data), size);
    const auto first = ue::host::ParseConfiguration(input);
    const auto second = ue::host::ParseConfiguration(input);

    if (static_cast<bool>(first) != static_cast<bool>(second))
    {
        std::abort();
    }

    if (first)
    {
        if (first->MaxContributions() != second->MaxContributions() ||
            first->MaxContributions() == 0 ||
            first->MaxContributions() > ue::host::MaximumContributions ||
            size > ue::host::MaximumDocumentBytes ||
            input.find('\0') != std::string_view::npos ||
            input.starts_with("\xEF\xBB\xBF"))
        {
            std::abort();
        }
    }
    else if (first.error() != second.error())
    {
        std::abort();
    }

    return 0;
}
