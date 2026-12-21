#if defined(UE_ACTIVATION_LOAD_ONLY)
#include <ue/abi/Extension.h>
#else
#include <ue/abi/Activation.h>
#endif

#include <stddef.h>

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_query(uint32_t major, uint32_t minor,
                                                        uint32_t capacity,
                                                        ue_abi_extension_descriptor* output)
{
    if (!output)
        return UE_ABI_INVALID_ARGUMENT;
    if (major != UE_ABI_MAJOR || minor != UE_ABI_MINOR)
        return UE_ABI_INCOMPATIBLE_VERSION;
    if (capacity < UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    output->struct_size = UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE;
    output->abi_major = UE_ABI_MAJOR;
    output->abi_minor = UE_ABI_MINOR;
    return UE_ABI_OK;
}

#if !defined(UE_ACTIVATION_LOAD_ONLY)
#if !defined(UE_ACTIVATION_NULL_INSTANCE)
static int instances[128];
static unsigned int next_instance;
#endif

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_query(uint32_t major, uint32_t minor,
                                                                   uint32_t capacity,
                                                                   ue_activation_descriptor* output)
{
    if (!output)
        return UE_ABI_INVALID_ARGUMENT;
    if (major != UE_ACTIVATION_ABI_MAJOR || minor != UE_ACTIVATION_ABI_MINOR)
        return UE_ABI_INCOMPATIBLE_VERSION;
    if (capacity < UE_ACTIVATION_DESCRIPTOR_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    output->struct_size = UE_ACTIVATION_DESCRIPTOR_V1_SIZE;
    output->abi_major = UE_ACTIVATION_ABI_MAJOR;
    output->abi_minor = UE_ACTIVATION_ABI_MINOR;
#if defined(UE_ACTIVATION_BAD_INTERFACE)
    output->struct_size = 0;
#elif defined(UE_ACTIVATION_BAD_VERSION)
    output->abi_minor = 99;
#endif
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_initialize(void** output)
{
    if (!output || *output)
        return UE_ABI_INVALID_ARGUMENT;
#if defined(UE_ACTIVATION_NULL_INSTANCE)
    return UE_ABI_OK;
#else
    if (next_instance >= 128)
        return UE_ABI_RESOURCE_EXHAUSTED;
    instances[next_instance] = 1;
    *output = &instances[next_instance++];
#if defined(UE_ACTIVATION_PARTIAL) || defined(UE_ACTIVATION_DIRTY)
    return UE_ABI_INTERNAL_ERROR;
#else
    return UE_ABI_OK;
#endif
#endif
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_cleanup(void* partial)
{
#if defined(UE_ACTIVATION_NULL_INSTANCE)
    return partial == NULL ? UE_ABI_OK : UE_ABI_INVALID_ARGUMENT;
#else
    if (!partial || *(int*)partial != 1)
        return UE_ABI_INVALID_ARGUMENT;
#if defined(UE_ACTIVATION_DIRTY)
    return UE_ABI_INTERNAL_ERROR;
#else
    *(int*)partial = 0;
    return UE_ABI_OK;
#endif
#endif
}
#endif
