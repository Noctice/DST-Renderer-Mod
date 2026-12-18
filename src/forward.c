#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>

/* Resolve only on the first forwarded call, outside DLL initialization. */
extern IMAGE_DOS_HEADER __ImageBase;

static BOOL CALLBACK dr_open_system_dbghelp(PINIT_ONCE once, PVOID arg, PVOID *out)
{
    WCHAR path[MAX_PATH + 16];
    UINT length = GetSystemDirectoryW(path, MAX_PATH);
    HMODULE module;
    (void)once;
    (void)arg;
    if (!length || length >= MAX_PATH) return FALSE;
    wcscpy(path + length, L"\\dbghelp.dll");
    module = LoadLibraryW(path);
    if (!module) return FALSE;
    if (module == (HMODULE)&__ImageBase) {
        FreeLibrary(module);
        return FALSE;
    }
    *out = module;
    return TRUE;
}

FARPROC dr_find_export(const char *name)
{
    static INIT_ONCE ready = INIT_ONCE_STATIC_INIT;
    PVOID module;
    DWORD previous = GetLastError();
    if (!InitOnceExecuteOnce(&ready, dr_open_system_dbghelp, NULL, &module))
        return NULL;
    FARPROC function = GetProcAddress((HMODULE)module, name);
    if (function) SetLastError(previous);
    return function;
}
