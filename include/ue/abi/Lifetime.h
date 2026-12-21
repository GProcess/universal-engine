#pragma once

#include <ue/abi/Extension.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define UE_LIFETIME_ABI_MAJOR UINT32_C(1)
#define UE_LIFETIME_ABI_MINOR UINT32_C(0)
#define UE_LIFETIME_DESCRIPTOR_V1_SIZE UINT32_C(16)
#define UE_LIFETIME_MODULE_RELEASE_ELIGIBLE UINT32_C(1)

    typedef struct ue_lifetime_descriptor
    {
        uint32_t struct_size;
        uint32_t abi_major;
        uint32_t abi_minor;
        uint32_t flags;
    } ue_lifetime_descriptor;

    // Query a separate lifecycle interface for an exact, quiescing instance.
    // Unknown flags are invalid. Failed queries leave output unchanged.
    typedef ue_abi_status(UE_ABI_CALL* ue_lifetime_query_fn)(
        void* instance, uint32_t major, uint32_t minor, uint32_t capacity,
        ue_lifetime_descriptor* output) UE_ABI_NOEXCEPT;

    // Stop all instance activity, unregister producer-owned callbacks and
    // drain producer-owned work synchronously. Success does not free instance.
    // Neither callback may retain host arguments or throw across the ABI.
    typedef ue_abi_status(UE_ABI_CALL* ue_lifetime_deactivate_fn)(void* instance) UE_ABI_NOEXCEPT;

    // Only after successful deactivation; release with the producer allocator.
    // Success means instance is no longer usable. Failure is terminal; no retry.
    typedef ue_abi_status(UE_ABI_CALL* ue_lifetime_release_fn)(void* instance) UE_ABI_NOEXCEPT;

    UE_ABI_API ue_abi_status UE_ABI_CALL
    ue_extension_lifetime_query(void* instance, uint32_t major, uint32_t minor, uint32_t capacity,
                                ue_lifetime_descriptor* output) UE_ABI_NOEXCEPT;
    UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_lifetime_deactivate(void* instance)
        UE_ABI_NOEXCEPT;
    UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_lifetime_release(void* instance)
        UE_ABI_NOEXCEPT;

#ifdef __cplusplus
}
#endif
