#include <ue/abi/Extension.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <type_traits>

namespace
{
    static_assert(sizeof(ue_abi_status) == 4);
    static_assert(sizeof(ue_abi_extension_descriptor) == UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE);
    static_assert(alignof(ue_abi_extension_descriptor) == 4);
    static_assert(offsetof(ue_abi_extension_descriptor, struct_size) == 0);
    static_assert(offsetof(ue_abi_extension_descriptor, abi_major) == 4);
    static_assert(offsetof(ue_abi_extension_descriptor, abi_minor) == 8);
    static_assert(std::is_standard_layout_v<ue_abi_extension_descriptor>);
    static_assert(std::is_trivially_copyable_v<ue_abi_extension_descriptor>);
    static_assert(std::is_same_v<decltype(&ue_extension_query), ue_abi_extension_query_fn>);
    static_assert(UE_ABI_OK == 0 && UE_ABI_INVALID_ARGUMENT == 1 &&
                  UE_ABI_INCOMPATIBLE_VERSION == 2 && UE_ABI_INSUFFICIENT_CAPACITY == 3 &&
                  UE_ABI_RESOURCE_EXHAUSTED == 4 && UE_ABI_INTERNAL_ERROR == 5);

    constexpr ue_abi_extension_descriptor Sentinel{71, 72, 73};
    constexpr std::array<std::uint32_t, 4> Guard{11, 22, 33, 44};

    struct SExtendedOutput
    {
        ue_abi_extension_descriptor Descriptor = Sentinel;
        std::array<std::uint32_t, 4> Tail = Guard;
    };

    bool Equals(const ue_abi_extension_descriptor& left,
                const ue_abi_extension_descriptor& right) noexcept
    {
        return left.struct_size == right.struct_size && left.abi_major == right.abi_major &&
               left.abi_minor == right.abi_minor;
    }

    bool Run()
    {
        const ue_abi_extension_query_fn query = &ue_extension_query;
        SExtendedOutput output{};

        if (query(UE_ABI_MAJOR, UE_ABI_MINOR, UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE, nullptr) !=
            UE_ABI_INVALID_ARGUMENT)
        {
            return false;
        }
        for (std::uint32_t capacity = 0; capacity < UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE; ++capacity)
        {
            if (query(UE_ABI_MAJOR, UE_ABI_MINOR, capacity, &output.Descriptor) !=
                    UE_ABI_INSUFFICIENT_CAPACITY ||
                !Equals(output.Descriptor, Sentinel) || output.Tail != Guard)
            {
                return false;
            }
        }
        for (const auto major :
             {UINT32_C(0), UINT32_C(2), std::numeric_limits<std::uint32_t>::max()})
        {
            if (query(major, UE_ABI_MINOR, UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE,
                      &output.Descriptor) != UE_ABI_INCOMPATIBLE_VERSION ||
                !Equals(output.Descriptor, Sentinel) || output.Tail != Guard)
            {
                return false;
            }
        }
        for (const auto minor : {UINT32_C(1), std::numeric_limits<std::uint32_t>::max()})
        {
            if (query(UE_ABI_MAJOR, minor, UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE,
                      &output.Descriptor) != UE_ABI_INCOMPATIBLE_VERSION ||
                !Equals(output.Descriptor, Sentinel) || output.Tail != Guard)
            {
                return false;
            }
        }
        const ue_abi_extension_descriptor expected{UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE,
                                                   UE_ABI_MAJOR, UE_ABI_MINOR};
        for (const auto capacity : {sizeof(output.Descriptor), sizeof(output)})
        {
            output.Descriptor = Sentinel;
            if (query(UE_ABI_MAJOR, UE_ABI_MINOR, static_cast<std::uint32_t>(capacity),
                      &output.Descriptor) != UE_ABI_OK ||
                !Equals(output.Descriptor, expected) || output.Tail != Guard)
            {
                return false;
            }
        }
        return true;
    }
} // namespace

int main()
{
    if (!Run())
    {
        std::cerr << "Native ABI qualification failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "Native ABI 1.0 qualification: OK\n";
    return EXIT_SUCCESS;
}
