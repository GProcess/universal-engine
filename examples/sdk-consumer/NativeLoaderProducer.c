#include <ue/abi/Extension.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance;
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
    {
        wchar_t path[4096];
        DWORD length = GetEnvironmentVariableW(L"UE_NATIVE_LOADER_MARKER", path, 4096);
        if (length > 0 && length < 4096)
        {
            HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file != INVALID_HANDLE_VALUE)
            {
                DWORD written = 0;
                WriteFile(file, "x", 1, &written, NULL);
                CloseHandle(file);
            }
        }
    }
    return TRUE;
}
#else
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

__attribute__((constructor)) static void OnLoad(void)
{
    const char* path = getenv("UE_NATIVE_LOADER_MARKER");
    if (path)
    {
        const int file = open(path, O_WRONLY | O_APPEND | O_CREAT, 0600);
        if (file >= 0)
        {
            const ssize_t written = write(file, "x", 1);
            (void)written;
            close(file);
        }
    }
}
#endif

#if !defined(UE_LOADER_MISSING_SYMBOL)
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
#if defined(UE_LOADER_BAD_ABI)
    output->struct_size = 0;
#endif
    return UE_ABI_OK;
}
#endif
