#if defined(UE_ACTIVATION_LOAD_ONLY)
#include <ue/abi/Extension.h>
#else
#include <ue/abi/Activation.h>
#endif

#include <stddef.h>
#include <stdlib.h>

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
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <stdio.h>
#endif

_Static_assert(sizeof(ue_activation_descriptor) == UE_ACTIVATION_DESCRIPTOR_V1_SIZE,
               "Activation descriptor layout");

static void Mark(char event)
{
#if defined(_WIN32)
    wchar_t path[4096];
    DWORD length = GetEnvironmentVariableW(L"UE_NATIVE_ACTIVATION_MARKER", path, 4096);
    if (length > 0 && length < 4096)
    {
        HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                  OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            WriteFile(file, &event, 1, &written, NULL);
            CloseHandle(file);
        }
    }
#else
    const char* path = getenv("UE_NATIVE_ACTIVATION_MARKER");
    if (path)
    {
        FILE* file = fopen(path, "ab");
        if (file)
        {
            fputc(event, file);
            fclose(file);
        }
    }
#endif
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_query(uint32_t major, uint32_t minor,
                                                                   uint32_t capacity,
                                                                   ue_activation_descriptor* output)
{
    Mark('Q');
    if (!output)
        return UE_ABI_INVALID_ARGUMENT;
    if (major != UE_ACTIVATION_ABI_MAJOR || minor != UE_ACTIVATION_ABI_MINOR)
        return UE_ABI_INCOMPATIBLE_VERSION;
    if (capacity < UE_ACTIVATION_DESCRIPTOR_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
#if defined(UE_ACTIVATION_BAD_STATUS)
    return UINT32_C(999);
#else
    output->struct_size = UE_ACTIVATION_DESCRIPTOR_V1_SIZE;
    output->abi_major = UE_ACTIVATION_ABI_MAJOR;
    output->abi_minor = UE_ACTIVATION_ABI_MINOR;
#if defined(UE_ACTIVATION_BAD_INTERFACE)
    output->struct_size = 0;
#elif defined(UE_ACTIVATION_BAD_VERSION)
    output->abi_minor = 99;
#endif
#if defined(UE_ACTIVATION_CHANGED_FAILURE)
    return UE_ABI_INTERNAL_ERROR;
#else
    return UE_ABI_OK;
#endif
#endif
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_initialize(void** output)
{
    Mark('I');
    if (!output || *output)
        return UE_ABI_INVALID_ARGUMENT;
#if defined(UE_ACTIVATION_NULL_INSTANCE)
    return UE_ABI_OK;
#elif defined(UE_ACTIVATION_NO_STATE)
    return UE_ABI_RESOURCE_EXHAUSTED;
#else
    int* instance = (int*)malloc(sizeof(int));
    if (!instance)
        return UE_ABI_RESOURCE_EXHAUSTED;
    *instance = 1;
    *output = instance;
#if defined(UE_ACTIVATION_PARTIAL) || defined(UE_ACTIVATION_DIRTY)
    return UE_ABI_INTERNAL_ERROR;
#else
    return UE_ABI_OK;
#endif
#endif
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_cleanup(void* partial)
{
    Mark('C');
    if (!partial)
        return UE_ABI_OK;
    if (*(int*)partial != 1)
        return UE_ABI_INVALID_ARGUMENT;
#if defined(UE_ACTIVATION_DIRTY)
    return UE_ABI_INTERNAL_ERROR;
#else
    free(partial);
    return UE_ABI_OK;
#endif
}
#endif
