// Independently compiled C11 identity producer. Only the ABI header is shared.
#include "interop/BoundedContribution.h"
#include <string.h>

#if defined(UE_BOUNDED_HOST_FIXTURE)
static const char* const names[] = {"sample.bytes", "sample.text", "sample.addends"};
#else
static const char* const names[] = {"sample.bytes", "sample.text", "sample.records"};
#endif
static const char* const representations[] = {"ue.boundary.bytes", "ue.boundary.utf8",
                                              "ue.interop.keyed_u64"};

ue_abi_status UE_ABI_CALL ue_extension_bounded_query(void* instance, uint32_t major, uint32_t minor,
                                                     uint32_t capacity,
                                                     ue_contribution_query_result* output)
{
    const ue_contribution_query_result result = {UE_CONTRIBUTION_QUERY_V1_SIZE, 1, 0, 3};
    if (!instance || !output)
        return UE_ABI_INVALID_ARGUMENT;
    if (major != 1 || minor != 0)
        return UE_ABI_INCOMPATIBLE_VERSION;
    if (capacity < sizeof(result))
        return UE_ABI_INSUFFICIENT_CAPACITY;
    *output = result;
    return UE_ABI_OK;
}

ue_abi_status UE_ABI_CALL ue_extension_bounded_describe(void* instance, uint32_t index,
                                                        uint32_t capacity,
                                                        ue_contribution_description* output)
{
    ue_contribution_description result = {0};
    if (!instance || !output || index >= 3)
        return UE_ABI_INVALID_ARGUMENT;
    if (capacity < sizeof(result))
        return UE_ABI_INSUFFICIENT_CAPACITY;
    result.struct_size = UE_CONTRIBUTION_DESCRIPTION_V1_SIZE;
    result.profile = UE_BOUNDED_PROFILE;
    result.version_major = 1;
    result.contract_major = 1;
    memcpy(result.id, names[index], strlen(names[index]));
    memcpy(result.kind, "sample.echo", sizeof("sample.echo"));
    memcpy(result.contract_id, names[index], strlen(names[index]));
    *output = result;
    return UE_ABI_OK;
}

static uint32_t read_u32(const uint8_t* bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
           bytes[3];
}

ue_abi_status UE_ABI_CALL ue_extension_bounded_invoke(void* instance, uint32_t index,
                                                      const uint8_t* input, uint32_t size,
                                                      uint8_t* output, uint32_t capacity,
                                                      uint32_t* written)
{
    static const uint8_t versions[24] = {0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    if (!instance || index >= 3 || !input || !output || !written || *written != 0)
        return UE_ABI_INVALID_ARGUMENT;
    ++*(uint32_t*)instance;
    // The host validates the payload before dispatch. Check the independent
    // envelope, declared identities and versions again before echoing it.
    const size_t n = strlen(names[index]);
    const size_t r = strlen(representations[index]);
    if (size < 40 + n + r || size > 40 + n + r + 8192 || memcmp(input, "UEBF\0\1\0\0", 8) != 0 ||
        read_u32(input + 8) != size - 12 || input[12] || input[13] != n || input[14] ||
        input[15] != r || memcmp(input + 16, versions, 24) != 0 ||
        memcmp(input + 40, names[index], n) != 0 ||
        memcmp(input + 40 + n, representations[index], r) != 0)
        return UE_ABI_INVALID_ARGUMENT;
    if (capacity < size)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    memcpy(output, input, size);
    *written = size;
    return UE_ABI_OK;
}
