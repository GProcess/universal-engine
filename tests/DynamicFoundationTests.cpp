#include "DynamicFoundation.hpp"

#include <cstdlib>

int main()
{
    return sdk_example::RunDynamicFoundation("ue-resource-fixture.txt",
                                             "ue-authority-replacement-fixture.txt", true)
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
