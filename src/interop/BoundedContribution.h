#pragma once

#include <ue/abi/Contribution.h>

#define UE_BOUNDED_ABI_MAJOR UINT32_C(1)
#define UE_BOUNDED_ABI_MINOR UINT32_C(0)
#define UE_BOUNDED_PROFILE UINT32_C(3)
#define UE_BOUNDED_FRAME_CAPACITY UINT32_C(8742)

#ifdef __cplusplus
extern "C"
{
#endif

    // Separate exports on an active instance. Only the fixed query and
    // description layouts are shared with the scalar contribution family.
    UE_ABI_API ue_abi_status UE_ABI_CALL
    ue_extension_bounded_query(void* instance, uint32_t major, uint32_t minor, uint32_t capacity,
                               ue_contribution_query_result* output) UE_ABI_NOEXCEPT;
    UE_ABI_API ue_abi_status UE_ABI_CALL
    ue_extension_bounded_describe(void* instance, uint32_t index, uint32_t capacity,
                                  ue_contribution_description* output) UE_ABI_NOEXCEPT;

    // Immutable input and disjoint output each carry one complete UEBF frame.
    // written starts at zero. No retention, no allocation transfer, no effects.
    // Failure leaves output and written unchanged. Success preserves spare capacity.
    UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_bounded_invoke(
        void* instance, uint32_t index, const uint8_t* input, uint32_t size, uint8_t* output,
        uint32_t capacity, uint32_t* written) UE_ABI_NOEXCEPT;

#ifdef __cplusplus
}
#endif
