#include "Commands.hpp"

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[])
#else
int main(int argc, char* argv[])
#endif
{
    // No enabled native set in the default deployment.
    return ue::host::RunHost(argc, argv, {});
}
