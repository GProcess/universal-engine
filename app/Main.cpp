#include <ue/Version.hpp>

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>

int main(int argc, char*[])
{
    try
    {
        if (argc > 1)
        {
            std::fputs("Error: command-line arguments are not supported.\n", stderr);

            return EXIT_FAILURE;
        }

        const auto version = ue::GetVersion();

        std::cout << "Universal Engine " << version.Major << '.' << version.Minor << '.'
                  << version.Patch << '\n';

        std::cout.flush();

        if (!std::cout)
        {
            std::fputs("Error: failed to write standard output.\n", stderr);

            return EXIT_FAILURE;
        }

        return EXIT_SUCCESS;
    }
    catch (const std::exception&)
    {
        std::fputs("Error: unexpected standard exception.\n", stderr);

        return EXIT_FAILURE;
    }
    catch (...)
    {
        std::fputs("Error: unexpected exception.\n", stderr);

        return EXIT_FAILURE;
    }
}
