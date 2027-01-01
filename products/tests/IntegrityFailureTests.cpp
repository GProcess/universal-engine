#include <ue/toolkit/Integrity.hpp>

#include "IntegrityFailureControl.hpp"

#include <array>
#include <cstdlib>
#include <iostream>

int main()
{
    using namespace ue::toolkit;
    using namespace ue::product_test;
    const std::array bytes{std::byte{1}, std::byte{2}, std::byte{3}};
    const auto clean = [] { return Control.Contexts == 0 && Control.Providers == 0; };
    for (const auto stage : {EFailure::Provider, EFailure::Context,
#if !defined(_WIN32)
                             EFailure::Initialize,
#endif
                             EFailure::Update, EFailure::Finish})
    {
        Control = {};
        Control.Failure = stage;
        const auto result = ComputeSha256(bytes);
        if (result || Control.Injected != 1 || !clean())
            return EXIT_FAILURE;
        const auto expected =
#if !defined(_WIN32)
            stage == EFailure::Provider ? std::errc::operation_not_supported :
#endif
                                          std::errc::io_error;
        if (result.error() != expected)
            return EXIT_FAILURE;
    }
    for (const auto stage : {EFailure::Update, EFailure::Finish})
    {
        Control = {};
        auto owner = Sha256Hasher::Create();
        if (!owner || Control.Contexts != 1)
            return EXIT_FAILURE;
        Control.Failure = stage;
        if (stage == EFailure::Update)
        {
            if (owner->Update(bytes))
                return EXIT_FAILURE;
        }
        else if (owner->Finish())
            return EXIT_FAILURE;
        if (Control.Injected != 1 || !clean() || owner->Update(bytes) || owner->Finish())
            return EXIT_FAILURE;
    }
    Control = {};
    {
        auto owner = Sha256Hasher::Create();
        if (!owner || Control.Contexts != 1 || !owner->Update(bytes))
            return EXIT_FAILURE;
    }
    if (!clean() || !ComputeSha256(bytes) || !clean() || Control.Injected != 0)
        return EXIT_FAILURE;
    std::cout << "Native provider boundary refusal, sticky failure and cleanup controls passed\n";
    return EXIT_SUCCESS;
}
