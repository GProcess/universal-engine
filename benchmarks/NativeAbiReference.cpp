#include <ue/abi/Extension.h>

extern "C" ue_abi_status UE_ABI_CALL
ue_benchmark_reference_query(uint32_t major, uint32_t minor, uint32_t capacity,
                             ue_abi_extension_descriptor* output) noexcept
{
    if (output == nullptr)
    {
        return UE_ABI_INVALID_ARGUMENT;
    }
    if (major != UE_ABI_MAJOR || minor != UE_ABI_MINOR)
    {
        return UE_ABI_INCOMPATIBLE_VERSION;
    }
    if (capacity < UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE)
    {
        return UE_ABI_INSUFFICIENT_CAPACITY;
    }
    *output = {UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE, UE_ABI_MAJOR, UE_ABI_MINOR};
    return UE_ABI_OK;
}
