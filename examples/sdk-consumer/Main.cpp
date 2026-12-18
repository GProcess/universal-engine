#include <ue/Version.hpp>
#include <ue/authority/FileReadAccess.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/Value.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>

int main()
{
    int number = 42;

    const auto mutableView = ue::information::MutableValueView::Borrow(number);
    const auto view = mutableView.AsReadOnly();

    if (mutableView.TryGet<int>() != &number || view.TryGet<int>() != &number ||
        view.TryGet<double>() != nullptr)
    {
        return EXIT_FAILURE;
    }

    *mutableView.TryGet<int>() = 84;

    if (number != 84 || *view.TryGet<int>() != 84)
    {
        return EXIT_FAILURE;
    }

    auto owned = ue::information::Value::MakeCopyable<int>(42);

    const auto ownedView = owned.AsReadOnly();
    const auto* ownedNumber = ownedView.TryGet<int>();

    if (!owned.HasValue() || !owned.CanClone() || ownedNumber == nullptr || *ownedNumber != 42 ||
        ownedView.TryGet<double>() != nullptr)
    {
        return EXIT_FAILURE;
    }

    auto cloned = owned.Clone();

    if (!cloned)
    {
        return EXIT_FAILURE;
    }

    auto* clonedNumber = cloned->AsMutable().TryGet<int>();

    if (clonedNumber == nullptr || clonedNumber == ownedNumber || *clonedNumber != 42)
    {
        return EXIT_FAILURE;
    }

    *clonedNumber = 84;

    if (*ownedNumber != 42 || *clonedNumber != 84)
    {
        return EXIT_FAILURE;
    }

    const std::error_code error = ue::EErrorCode::InvalidState;

    if (!error || error.category().name() != std::string_view{"universal_engine"})
    {
        return EXIT_FAILURE;
    }

    std::array<char, 32> buffer{};

    ue::authority::FileReadAccess denied;

    const auto rejected = denied.Read(buffer);

    if (rejected || rejected.error() != std::make_error_code(std::errc::permission_denied))
    {
        return EXIT_FAILURE;
    }

    auto access = ue::authority::GrantFileRead("ue-sdk-fixture.txt");

    if (!access || !access->IsValid())
    {
        return EXIT_FAILURE;
    }

    const ue::TResult<std::size_t> read = access->Read(buffer);

    if (!read || std::string_view{buffer.data(), *read} != "Universal Engine")
    {
        return EXIT_FAILURE;
    }

    const auto end = access->Read(buffer);

    if (!end || *end != 0)
    {
        return EXIT_FAILURE;
    }

    const auto closed = access->Close();

    if (!closed || access->IsValid())
    {
        return EXIT_FAILURE;
    }

    const auto version = ue::GetVersion();

    std::cout << "Universal Engine " << version.Major << '.' << version.Minor << '.'
              << version.Patch << '\n';

    std::cout.flush();

    return std::cout ? EXIT_SUCCESS : EXIT_FAILURE;
}
