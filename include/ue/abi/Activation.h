#pragma once

#include <ue/abi/Extension.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define UE_ACTIVATION_ABI_MAJOR UINT32_C(1)
#define UE_ACTIVATION_ABI_MINOR UINT32_C(0)
#define UE_ACTIVATION_DESCRIPTOR_V1_SIZE UINT32_C(12)

    typedef struct ue_activation_descriptor
    {
        uint32_t struct_size;
        uint32_t abi_major;
        uint32_t abi_minor;
    } ue_activation_descriptor;

    // Separate negotiation; this does not change the base extension descriptor.
    // Query must not create an instance or retain the output.
    typedef ue_abi_status(UE_ABI_CALL* ue_activation_query_fn)(
        uint32_t major, uint32_t minor, uint32_t capacity,
        ue_activation_descriptor* output) UE_ABI_NOEXCEPT;

    // Output initially contains NULL. The producer owns all instance memory.
    // On failure, return any partial state through output for cleanup.
    // Never retain the output pointer or throw across the C boundary.
    typedef ue_abi_status(UE_ABI_CALL* ue_activation_initialize_fn)(void** output) UE_ABI_NOEXCEPT;

    // Called exactly once following failed initialization (including NULL).
    // OK confirms contract cleanup, not rollback of arbitrary external effects.
    // Do not call for a successfully activated instance. No retry on failure.
    typedef ue_abi_status(UE_ABI_CALL* ue_activation_cleanup_fn)(void* partial) UE_ABI_NOEXCEPT;

    UE_ABI_API ue_abi_status UE_ABI_CALL
    ue_extension_activation_query(uint32_t major, uint32_t minor, uint32_t capacity,
                                  ue_activation_descriptor* output) UE_ABI_NOEXCEPT;
    UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_initialize(void** output)
        UE_ABI_NOEXCEPT;
    UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_cleanup(void* partial)
        UE_ABI_NOEXCEPT;

#ifdef __cplusplus
}
#endif
