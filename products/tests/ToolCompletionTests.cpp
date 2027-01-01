#include "../development/src/ToolCompletion.hpp"

#include <cstdlib>

int main()
{
    using namespace ue::development::detail;
    ToolTreeObservation observation;
    if (observation.Empty())
        return EXIT_FAILURE;
    observation.Update(true);
    if (!observation.Empty())
        return EXIT_FAILURE;
    observation.Update(std::unexpected(std::make_error_code(std::errc::io_error)));
    if (observation.Empty())
        return EXIT_FAILURE;
    observation.Update(true);
    observation.Update(false);
    if (observation.Empty())
        return EXIT_FAILURE;
    for (unsigned bits = 0; bits < 64; ++bits)
    {
        const bool created = (bits & 1U) != 0;
        const bool result = ToolCollected(created, (bits & 2U) != 0, (bits & 4U) != 0,
                                          (bits & 8U) != 0, (bits & 16U) != 0,
                                          (bits & 32U) != 0);
        if (result != (!created || bits == 63U))
            return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
