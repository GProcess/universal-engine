#include <ue/Version.hpp>

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <type_traits>

static_assert(std::is_same_v<decltype(ue::GetVersion()), ue::SVersion>);
static_assert(std::is_same_v<decltype(ue::GetVersionString()), std::string_view>);
static_assert(noexcept(ue::GetVersion()));
static_assert(noexcept(ue::GetVersionString()));

int main(int argc, char* argv[])
{
    if (argc != 3)
    {
        std::cerr << "Expected numeric and complete version arguments are required.\n";
        return EXIT_FAILURE;
    }

    const auto version = ue::GetVersion();

    const auto actualVersion = std::to_string(version.Major) + "." + std::to_string(version.Minor) +
                               "." + std::to_string(version.Patch);

    if (actualVersion != argv[1])
    {
        std::cerr << "Expected version: " << argv[1] << '\n'
                  << "Actual version: " << actualVersion << '\n';

        return EXIT_FAILURE;
    }

    const auto identity = ue::GetVersionString();

    if (identity.empty() || identity != argv[2] || identity.data() != ue::GetVersionString().data())
    {
        std::cerr << "Expected release identity: " << argv[2] << '\n'
                  << "Actual release identity: " << identity << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
