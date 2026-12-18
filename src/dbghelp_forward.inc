#include "dbghelp_proxy.h"

/* --- Lazy-forwarding proxy for real system32\dbghelp.dll ----------------- */

void *g_dbghelp_procs[SJ_DBGHELP_NUM_EXPORTS] = { 0 };
static HMODULE volatile g_real_dbghelp = NULL;
static HMODULE g_self_module = NULL;

void *sj_resolve_dbghelp(uint32_t idx)
{
  HMODULE mod;
  FARPROC fn;

  if (idx >= SJ_DBGHELP_NUM_EXPORTS)
    return NULL;

  mod = (HMODULE)g_real_dbghelp;
  if (!mod) {
    char sysdir[MAX_PATH];
    char path[MAX_PATH + 32];
    UINT n = GetSystemDirectoryA(sysdir, (UINT)sizeof(sysdir));
    if (n == 0 || n >= sizeof(sysdir) - 16)
      return NULL;
    snprintf(path, sizeof(path), "%s\\dbghelp.dll", sysdir);
    HMODULE loaded = LoadLibraryA(path);
    if (!loaded)
      return NULL;
    if (loaded == g_self_module) {
      /* Guard against self-recursion if system32 resolves back to this proxy. */
      FreeLibrary(loaded);
      return NULL;
    }
    HMODULE prev = (HMODULE)InterlockedCompareExchangePointer(
        (PVOID volatile *)&g_real_dbghelp, loaded, NULL);
    if (prev != NULL) {
      FreeLibrary(loaded);
      mod = prev;
    } else {
      mod = loaded;
    }
  }

  fn = GetProcAddress(mod, g_dbghelp_names[idx]);
  if (fn) {
    HMODULE fn_mod = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)(uintptr_t)fn, &fn_mod) &&
        fn_mod == g_self_module) {
      return NULL;
    }
    InterlockedExchangePointer(&g_dbghelp_procs[idx], (PVOID)fn);
  }
  return (void *)fn;
}
