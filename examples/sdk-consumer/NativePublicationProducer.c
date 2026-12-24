#include <ue/abi/Activation.h>
#if !defined(UE_PUBLICATION_MISSING)
#include <ue/abi/Contribution.h>
#endif

#include <stddef.h>
#include <stdlib.h>

#if defined(UE_TEST_LOADING_TARGET)
static void Mark(char event);
#endif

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
#if defined(UE_TEST_LOADING_TARGET)
    Mark('B');
#if defined(UE_TEST_LOADING_BAD_ABI)
    output->struct_size = 0;
#endif
#endif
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
    int* instance = (int*)malloc(sizeof(int));
    if (!instance)
        return UE_ABI_RESOURCE_EXHAUSTED;
    *instance = 17;
    *output = instance;
#if defined(UE_TEST_LOADING_TARGET)
    Mark('A');
#endif
#if defined(UE_REPLACEMENT_BAD_ACTIVATE)
    return UE_ABI_INTERNAL_ERROR;
#else
    return UE_ABI_OK;
#endif
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_activation_cleanup(void* partial)
{
    free(partial);
    return UE_ABI_OK;
}

#if !defined(UE_PUBLICATION_MISSING)
#include <string.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <stdio.h>
#endif

_Static_assert(sizeof(ue_contribution_query_result) == UE_CONTRIBUTION_QUERY_V1_SIZE,
               "Contribution query layout");
_Static_assert(sizeof(ue_contribution_description) == UE_CONTRIBUTION_DESCRIPTION_V1_SIZE,
               "Contribution description layout");
_Static_assert(offsetof(ue_contribution_description, id) == 32, "Contribution identity offset");

static void Mark(char event)
{
#if defined(_WIN32)
    wchar_t path[4096];
    DWORD length = GetEnvironmentVariableW(L"UE_NATIVE_PUBLICATION_MARKER", path, 4096);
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
    const char* path = getenv("UE_NATIVE_PUBLICATION_MARKER");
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

#if defined(UE_TEST_LOADING_TARGET)
#if defined(_WIN32)
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance;
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
        Mark('X');
    return TRUE;
}
#else
__attribute__((constructor)) static void OnLoad(void)
{
    Mark('X');
}
#endif
#endif

#if defined(UE_REPLACEMENT_NEW)
#define UE_FIXTURE_INCREMENT UINT64_C(2)
#else
#define UE_FIXTURE_INCREMENT UINT64_C(1)
#endif

static int Valid(void* instance)
{
    return instance && *(const int*)instance == 17;
}

UE_ABI_API ue_abi_status UE_ABI_CALL
ue_extension_contribution_query(void* instance, uint32_t major, uint32_t minor, uint32_t capacity,
                                ue_contribution_query_result* output)
{
    Mark('Q');
    if (!Valid(instance) || !output)
        return UE_ABI_INVALID_ARGUMENT;
    if (major != UE_CONTRIBUTION_ABI_MAJOR || minor != UE_CONTRIBUTION_ABI_MINOR)
        return UE_ABI_INCOMPATIBLE_VERSION;
    if (capacity < UE_CONTRIBUTION_QUERY_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
#if defined(UE_PUBLICATION_BAD_STATUS)
    return UINT32_C(999);
#else
    output->struct_size = UE_CONTRIBUTION_QUERY_V1_SIZE;
    output->abi_major = UE_CONTRIBUTION_ABI_MAJOR;
    output->abi_minor = UE_CONTRIBUTION_ABI_MINOR;
    output->count = 2;
#if defined(UE_REPLACEMENT_MISSING_CONTRIBUTION)
    output->count = 1;
#endif
#if defined(UE_PUBLICATION_BAD_COUNT)
    output->count = UE_CONTRIBUTION_MAX_COUNT + 1;
#elif defined(UE_PUBLICATION_BAD_VERSION)
    output->abi_minor = 99;
#endif
    return UE_ABI_OK;
#endif
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_contribution_describe(
    void* instance, uint32_t index, uint32_t capacity, ue_contribution_description* output)
{
    Mark('D');
    if (!Valid(instance) || !output || index > 1)
        return UE_ABI_INVALID_ARGUMENT;
    if (capacity < UE_CONTRIBUTION_DESCRIPTION_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    memset(output, 0, sizeof(*output));
    output->struct_size = UE_CONTRIBUTION_DESCRIPTION_V1_SIZE;
    output->version_major = 1;
#if defined(UE_REPLACEMENT_INCOMPATIBLE)
    output->version_minor = 1;
#endif
    output->contract_major = 1;
    memcpy(output->kind, "demo.operation", sizeof("demo.operation"));
#if defined(UE_PUBLICATION_DUPLICATE)
    index = 0;
#endif
    if (index == 0)
    {
        output->profile = UE_CONTRIBUTION_SCALAR;
        memcpy(output->id, "demo.scalar", sizeof("demo.scalar"));
        memcpy(output->contract_id, "demo.scalar_contract", sizeof("demo.scalar_contract"));
    }
    else
    {
        output->profile = UE_CONTRIBUTION_PROTECTED_SCALAR;
        memcpy(output->id, "demo.protected", sizeof("demo.protected"));
        memcpy(output->contract_id, "demo.protected_contract", sizeof("demo.protected_contract"));
#if defined(UE_PUBLICATION_BAD_DESC)
        output->struct_size = 0;
#elif defined(UE_PUBLICATION_BAD_ID)
        memset(output->id, 'x', sizeof(output->id));
#elif defined(UE_PUBLICATION_BAD_PROFILE)
        output->profile = 99;
#endif
    }
    return UE_ABI_OK;
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_contribution_invoke(
    void* instance, uint32_t index, uint64_t input, uint32_t capacity, uint64_t* output,
    uint32_t* written, const ue_contribution_effect_bridge* effects)
{
    Mark('I');
    if (!Valid(instance) || index > 1 || !output || !written || *written != 0)
        return UE_ABI_INVALID_ARGUMENT;
    if (capacity < UE_CONTRIBUTION_SCALAR_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
    if (index == 0)
    {
        if (effects)
            return UE_ABI_INVALID_ARGUMENT;
        if (input == UINT64_MAX)
            return UE_ABI_INTERNAL_ERROR;
        if (input == UINT64_MAX - 1)
            return UE_ABI_OK; // Deliberately malformed successful output.
        if (input == UINT64_MAX - 2)
            return UINT32_C(999);
        *output = input == UINT64_MAX - 3 ? 0 : input + UE_FIXTURE_INCREMENT;
    }
    else
    {
        if (!effects || !effects->context || !effects->perform)
            return UE_ABI_INVALID_ARGUMENT;
        uint64_t response = 0;
        const ue_abi_status status = effects->perform(
            effects->context, input == 99 ? 1U : 0U, input, UE_CONTRIBUTION_SCALAR_SIZE, &response);
        if (input == 98)
            return UE_ABI_INTERNAL_ERROR; // A completed effect is not rolled back.
        if (status != UE_ABI_OK && input != 99)
            return status;
        // For 99 deliberately ignore the bridge refusal. Host must reject.
        *output = response + UE_FIXTURE_INCREMENT;
    }
    *written = UE_CONTRIBUTION_SCALAR_SIZE;
    return UE_ABI_OK;
}
#endif

#if defined(UE_TEST_LIFETIME) && !defined(UE_LIFETIME_LEGACY)
#include <ue/abi/Lifetime.h>

_Static_assert(sizeof(ue_lifetime_descriptor) == UE_LIFETIME_DESCRIPTOR_V1_SIZE,
               "Lifetime descriptor layout");
_Static_assert(offsetof(ue_lifetime_descriptor, flags) == 12, "Lifetime flags offset");

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_lifetime_query(void* instance, uint32_t major,
                                                                 uint32_t minor, uint32_t capacity,
                                                                 ue_lifetime_descriptor* output)
{
    Mark('L');
    if (!Valid(instance) || !output)
        return UE_ABI_INVALID_ARGUMENT;
    if (major != UE_LIFETIME_ABI_MAJOR || minor != UE_LIFETIME_ABI_MINOR)
        return UE_ABI_INCOMPATIBLE_VERSION;
    if (capacity < UE_LIFETIME_DESCRIPTOR_V1_SIZE)
        return UE_ABI_INSUFFICIENT_CAPACITY;
#if defined(UE_LIFETIME_BAD_STATUS)
    return UINT32_C(999);
#else
    output->struct_size = UE_LIFETIME_DESCRIPTOR_V1_SIZE;
    output->abi_major = UE_LIFETIME_ABI_MAJOR;
    output->abi_minor = UE_LIFETIME_ABI_MINOR;
    output->flags = UE_LIFETIME_MODULE_RELEASE_ELIGIBLE;
#if defined(UE_LIFETIME_BAD_FLAGS)
    output->flags = UINT32_C(2);
#elif defined(UE_LIFETIME_BAD_VERSION)
    output->abi_minor = UINT32_C(99);
#elif defined(UE_LIFETIME_RETAIN)
    output->flags = UINT32_C(0);
#endif
    return UE_ABI_OK;
#endif
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_lifetime_deactivate(void* instance)
{
    Mark('D');
    if (!Valid(instance))
        return UE_ABI_INVALID_ARGUMENT;
#if defined(UE_LIFETIME_BAD_DEACTIVATE)
    return UE_ABI_INTERNAL_ERROR;
#else
    *(int*)instance = 18;
    return UE_ABI_OK;
#endif
}

UE_ABI_API ue_abi_status UE_ABI_CALL ue_extension_lifetime_release(void* instance)
{
    Mark('R');
    if (!instance || *(int*)instance != 18)
        return UE_ABI_INVALID_ARGUMENT;
    free(instance);
#if defined(UE_LIFETIME_BAD_RELEASE)
    // The host cannot know whether memory was released; it must not retry.
    return UE_ABI_INTERNAL_ERROR;
#else
    return UE_ABI_OK;
#endif
}
#endif
