#pragma once

#include <ue/abi/Extension.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define UE_CONTRIBUTION_ABI_MAJOR UINT32_C(1)
#define UE_CONTRIBUTION_ABI_MINOR UINT32_C(0)
#define UE_CONTRIBUTION_QUERY_V1_SIZE UINT32_C(16)
#define UE_CONTRIBUTION_DESCRIPTION_V1_SIZE UINT32_C(416)
#define UE_CONTRIBUTION_MAX_COUNT UINT32_C(64)
#define UE_CONTRIBUTION_ID_CAPACITY 128
#define UE_CONTRIBUTION_SCALAR_SIZE UINT32_C(8)
#define UE_CONTRIBUTION_SCALAR UINT32_C(1)
#define UE_CONTRIBUTION_PROTECTED_SCALAR UINT32_C(2)

    typedef struct ue_contribution_query_result
    {
        uint32_t struct_size;
        uint32_t abi_major;
        uint32_t abi_minor;
        uint32_t count;
    } ue_contribution_query_result;

    typedef struct ue_contribution_description
    {
        uint32_t struct_size;
        uint32_t profile;
        uint32_t version_major;
        uint32_t version_minor;
        uint32_t version_patch;
        uint32_t contract_major;
        uint32_t contract_minor;
        uint32_t contract_patch;
        char id[UE_CONTRIBUTION_ID_CAPACITY];
        char kind[UE_CONTRIBUTION_ID_CAPACITY];
        char contract_id[UE_CONTRIBUTION_ID_CAPACITY];
    } ue_contribution_description;

    // Synchronous, invocation-scoped bridge to one host-selected protected effect.
    // The only supported ordinal is zero. On failure response remains unchanged.
    typedef ue_abi_status(UE_ABI_CALL* ue_contribution_effect_fn)(
        void* context, uint32_t ordinal, uint64_t request, uint32_t capacity,
        uint64_t* response) UE_ABI_NOEXCEPT;

    typedef struct ue_contribution_effect_bridge
    {
        void* context;
        ue_contribution_effect_fn perform;
    } ue_contribution_effect_bridge;

    // Query and description operate on an active instance and must not publish
    // or invoke behavior. All outputs are caller-owned, unchanged on failure.
    typedef ue_abi_status(UE_ABI_CALL* ue_contribution_query_fn)(
        void* instance, uint32_t major, uint32_t minor, uint32_t capacity,
        ue_contribution_query_result* output) UE_ABI_NOEXCEPT;
    typedef ue_abi_status(UE_ABI_CALL* ue_contribution_describe_fn)(
        void* instance, uint32_t index, uint32_t capacity,
        ue_contribution_description* output) UE_ABI_NOEXCEPT;

    // The host initializes written to zero. On success write exactly eight
    // bytes and report eight; on failure leave output and written unchanged.
    // Never retain borrowed pointers, call the bridge asynchronously, or throw.
    // The bridge is NULL for the effect-free profile.
    typedef ue_abi_status(UE_ABI_CALL* ue_contribution_invoke_fn)(
        void* instance, uint32_t index, uint64_t input, uint32_t capacity, uint64_t* output,
        uint32_t* written, const ue_contribution_effect_bridge* effects) UE_ABI_NOEXCEPT;

    UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_contribution_query(
        void* instance, uint32_t major, uint32_t minor, uint32_t capacity,
        ue_contribution_query_result* output) UE_ABI_NOEXCEPT;
    UE_ABI_API ue_abi_status UE_ABI_CALL
    ue_extension_contribution_describe(void* instance, uint32_t index, uint32_t capacity,
                                       ue_contribution_description* output) UE_ABI_NOEXCEPT;
    UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_contribution_invoke(
        void* instance, uint32_t index, uint64_t input, uint32_t capacity, uint64_t* output,
        uint32_t* written, const ue_contribution_effect_bridge* effects) UE_ABI_NOEXCEPT;

#ifdef __cplusplus
}
#endif
