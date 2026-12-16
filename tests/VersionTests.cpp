#include <ue/Version.hpp>

#include <cstdlib>
#include <iostream>
#include <string>

int main(int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "Expected version argument is missing.\n";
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

    return EXIT_SUCCESS;
}
