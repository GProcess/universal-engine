#include "../../app/host/Commands.hpp"
#include "Applications.hpp"

#ifdef UE_INSTALLED_APPLICATIONS
#include <ApplicationPins.hpp>

// Only the dedicated executable owns the immutable build-time identities.
std::string_view sample::Deployment::InstalledDigests() noexcept
{
    return UE_APPLICATION_DIGESTS;
}
#endif

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    try
    {
        const sample::Deployment deployment;
        const auto profile = deployment.Profile();
        return ue::host::RunHost(argc, argv, {}, {&profile, 1});
    }
    catch (...)
    {
        std::fputs("Application deployment unavailable.\n", stderr);
        return EXIT_FAILURE;
    }
}
