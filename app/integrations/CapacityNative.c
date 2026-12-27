#include <ue/abi/Activation.h>
#include <ue/abi/Contribution.h>
#include <ue/abi/Lifetime.h>

#include <stdlib.h>
#include <string.h>

typedef struct
{
    int active;
} State;

static int Active(const void* instance)
{
    return instance && ((const State*)instance)->active;
}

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
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_initialize(void** output)
{
    if (!output || *output)
        return UE_ABI_INVALID_ARGUMENT;
    State* state = (State*)malloc(sizeof(State));
    if (!state)
        return UE_ABI_RESOURCE_EXHAUSTED;
    state->active = 1;
    *output = state;
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_cleanup(void* partial)
{
    free(partial);
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL
ue_extension_contribution_query(void* instance, uint32_t major, uint32_t minor, uint32_t capacity,
                                ue_contribution_query_result* output)
{
    if (!Active(instance) || !output)
        return UE_ABI_INVALID_ARGUMENT;
    if (major != UE_CONTRIBUTION_ABI_MAJOR || minor != UE_CONTRIBUTION_ABI_MINOR)
        return UE_ABI_INCOMPATIBLE_VERSION;
    if (capacity < UE_CONTRIBUTION_QUERY_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    output->struct_size = UE_CONTRIBUTION_QUERY_V1_SIZE;
    output->abi_major = UE_CONTRIBUTION_ABI_MAJOR;
    output->abi_minor = UE_CONTRIBUTION_ABI_MINOR;
    output->count = 1;
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_contribution_describe(
    void* instance, uint32_t index, uint32_t capacity, ue_contribution_description* output)
{
    if (!Active(instance) || index != 0 || !output)
        return UE_ABI_INVALID_ARGUMENT;
    if (capacity < UE_CONTRIBUTION_DESCRIPTION_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    memset(output, 0, sizeof(*output));
    output->struct_size = UE_CONTRIBUTION_DESCRIPTION_V1_SIZE;
    output->profile = UE_CONTRIBUTION_SCALAR;
    output->version_major = 1;
    output->contract_major = 1;
    memcpy(output->id, "ue.capacity.block_count", sizeof("ue.capacity.block_count"));
    memcpy(output->kind, "ue.capacity.operation", sizeof("ue.capacity.operation"));
    memcpy(output->contract_id, "ue.capacity.bytes_to_blocks",
           sizeof("ue.capacity.bytes_to_blocks"));
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_contribution_invoke(
    void* instance, uint32_t index, uint64_t input, uint32_t capacity, uint64_t* output,
    uint32_t* written, const ue_contribution_effect_bridge* effects)
{
    if (!Active(instance) || index != 0 || !output || !written || *written != 0 || effects)
        return UE_ABI_INVALID_ARGUMENT;
    if (capacity < UE_CONTRIBUTION_SCALAR_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    // Division before addition avoids overflow at UINT64_MAX.
    *output = input / UINT64_C(4096) + (input % UINT64_C(4096) != 0);
    *written = UE_CONTRIBUTION_SCALAR_SIZE;
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_lifetime_query(void* instance, uint32_t major,
                                                                 uint32_t minor, uint32_t capacity,
                                                                 ue_lifetime_descriptor* output)
{
    if (!Active(instance) || !output)
        return UE_ABI_INVALID_ARGUMENT;
    if (major != UE_LIFETIME_ABI_MAJOR || minor != UE_LIFETIME_ABI_MINOR)
        return UE_ABI_INCOMPATIBLE_VERSION;
    if (capacity < UE_LIFETIME_DESCRIPTOR_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    output->struct_size = UE_LIFETIME_DESCRIPTOR_V1_SIZE;
    output->abi_major = UE_LIFETIME_ABI_MAJOR;
    output->abi_minor = UE_LIFETIME_ABI_MINOR;
    output->flags = UE_LIFETIME_MODULE_RELEASE_ELIGIBLE;
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_lifetime_deactivate(void* instance)
{
    if (!Active(instance))
        return UE_ABI_INVALID_ARGUMENT;
    ((State*)instance)->active = 0;
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_lifetime_release(void* instance)
{
    if (!instance || Active(instance))
        return UE_ABI_INVALID_ARGUMENT;
    free(instance);
    return UE_ABI_OK;
}
