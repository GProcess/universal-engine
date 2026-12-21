#pragma once

#include <stdint.h>

#if defined(_WIN32)
#define UE_ABI_CALL __cdecl
#if defined(UE_ABI_EXPORT_EXTENSION)
#define UE_ABI_API __declspec(dllexport)
#elif defined(UE_ABI_IMPORT_EXTENSION)
#define UE_ABI_API __declspec(dllimport)
#else
#define UE_ABI_API
#endif
#else
#define UE_ABI_CALL
#if defined(UE_ABI_EXPORT_EXTENSION) && (defined(__GNUC__) || defined(__clang__))
#define UE_ABI_API __attribute__((visibility("default")))
#else
#define UE_ABI_API
#endif
#endif

#if defined(UE_ABI_EXPORT_EXTENSION) && defined(UE_ABI_IMPORT_EXTENSION)
#error Conflicting extension linkage configuration
#endif

#ifdef __cplusplus
#define UE_ABI_NOEXCEPT noexcept
extern "C"
{
#else
#define UE_ABI_NOEXCEPT
#endif

    typedef uint32_t ue_abi_status;

#define UE_ABI_OK UINT32_C(0)
#define UE_ABI_INVALID_ARGUMENT UINT32_C(1)
#define UE_ABI_INCOMPATIBLE_VERSION UINT32_C(2)
#define UE_ABI_INSUFFICIENT_CAPACITY UINT32_C(3)
#define UE_ABI_RESOURCE_EXHAUSTED UINT32_C(4)
#define UE_ABI_INTERNAL_ERROR UINT32_C(5)

#define UE_ABI_MAJOR UINT32_C(1)
#define UE_ABI_MINOR UINT32_C(0)
#define UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE UINT32_C(12)

    typedef struct ue_abi_extension_descriptor
    {
        uint32_t struct_size;
        uint32_t abi_major;
        uint32_t abi_minor;
    } ue_abi_extension_descriptor;

    // The caller owns a valid, naturally aligned descriptor and its stated capacity.
    // On failure, a valid output remains unchanged. No pointer is retained.
    typedef ue_abi_status(UE_ABI_CALL* ue_abi_extension_query_fn)(
        uint32_t requested_major, uint32_t requested_minor, uint32_t output_capacity,
        ue_abi_extension_descriptor* output) UE_ABI_NOEXCEPT;

    UE_ABI_API ue_abi_status UE_ABI_CALL
    ue_extension_query(uint32_t requested_major, uint32_t requested_minor, uint32_t output_capacity,
                       ue_abi_extension_descriptor* output) UE_ABI_NOEXCEPT;

#ifdef __cplusplus
}
#endif
