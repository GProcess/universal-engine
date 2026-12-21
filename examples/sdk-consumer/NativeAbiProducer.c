#include <ue/abi/Extension.h>

#include <stddef.h>

_Static_assert(sizeof(ue_abi_status) == 4, "Status width");
_Static_assert(sizeof(ue_abi_extension_descriptor) == UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE,
               "Descriptor size");
_Static_assert(_Alignof(ue_abi_extension_descriptor) == 4, "Descriptor alignment");
_Static_assert(offsetof(ue_abi_extension_descriptor, struct_size) == 0, "Size offset");
_Static_assert(offsetof(ue_abi_extension_descriptor, abi_major) == 4, "Major offset");
_Static_assert(offsetof(ue_abi_extension_descriptor, abi_minor) == 8, "Minor offset");

UE_ABI_API ue_abi_status UE_ABI_CALL
ue_extension_query(uint32_t requested_major, uint32_t requested_minor, uint32_t output_capacity,
                   ue_abi_extension_descriptor* output) UE_ABI_NOEXCEPT
{
    if (output == NULL)
    {
        return UE_ABI_INVALID_ARGUMENT;
    }
    if (requested_major != UE_ABI_MAJOR || requested_minor != UE_ABI_MINOR)
    {
        return UE_ABI_INCOMPATIBLE_VERSION;
    }
    if (output_capacity < UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE)
    {
        return UE_ABI_INSUFFICIENT_CAPACITY;
    }

    const ue_abi_extension_descriptor descriptor = {UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE,
                                                    UE_ABI_MAJOR, UE_ABI_MINOR};
    *output = descriptor;
    return UE_ABI_OK;
}
