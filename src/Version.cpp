#include <ue/Version.hpp>

namespace ue
{
    SVersion GetVersion() noexcept
    {
        return {UE_VERSION_MAJOR, UE_VERSION_MINOR, UE_VERSION_PATCH};
    }

    std::string_view GetVersionString() noexcept
    {
        return UE_VERSION_STRING;
    }
} // namespace ue
