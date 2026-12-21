#include "ExecutionInteraction.hpp"

#include <cstdlib>
#include <iostream>

int main()
{
    if (!sdk_example::RunExecutionInteraction())
    {
        std::cerr << "Execution and interaction qualification failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "Execution and interaction qualification: OK\n";
    return EXIT_SUCCESS;
}
