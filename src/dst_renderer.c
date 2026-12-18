/* Standalone Win64 rendering only. Loaded at process startup via DST's
** existing dbghelp import. No Lua, plugin host, engine or reporter init. */
#include <stdarg.h>
#include <wchar.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <emmintrin.h>
#include "client.h"
#include "mesh.h"
#include "animation.inc"
#include "install.inc"

static wchar_t log_path[MAX_PATH];

static void render_log(const char *fmt, ...)
{
  char line[1024];
  DWORD written;
  HANDLE file;
  va_list ap;
  int n;
  if (!log_path[0]) return;
  va_start(ap, fmt);
  n = vsnprintf(line, sizeof(line) - 2, fmt, ap);
  va_end(ap);
  if (n < 0) return;
  if ((size_t)n > sizeof(line) - 3) n = sizeof(line) - 3;
  line[n++] = '\r';
  line[n++] = '\n';
  file = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                     NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (file != INVALID_HANDLE_VALUE) {
    WriteFile(file, line, (DWORD)n, &written, NULL);
    CloseHandle(file);
  }
}

static int render_supported(const wchar_t *name, const IMAGE_NT_HEADERS64 *nt)
{
  return !_wcsicmp(name, L"dontstarve_steam_x64.exe") &&
         nt->Signature == IMAGE_NT_SIGNATURE &&
         nt->FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
         nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
         nt->FileHeader.TimeDateStamp == DR_RENDER_TIMESTAMP &&
         nt->OptionalHeader.SizeOfImage == DR_RENDER_IMAGE_SIZE &&
         nt->OptionalHeader.AddressOfEntryPoint == DR_RENDER_ENTRY_POINT;
}

static void render_init(void)
{
  wchar_t path[MAX_PATH], *name;
  DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
  const IMAGE_DOS_HEADER *host = (const IMAGE_DOS_HEADER *)GetModuleHandleW(NULL);
  const IMAGE_NT_HEADERS64 *nt;
  const char *disabled;
  if (!host || !n || n >= MAX_PATH || host->e_magic != IMAGE_DOS_SIGNATURE) return;
  name = wcsrchr(path, L'\\');
  if (!name) return;
  ++name;
  if (_wcsicmp(name, L"dontstarve_steam_x64.exe")) return;
  n = GetEnvironmentVariableW(L"LOCALAPPDATA", log_path, MAX_PATH);
  if (n && n < MAX_PATH - 16)
    wcscat(log_path, L"\\DSTRender.log");
  else
    log_path[0] = 0;
  nt = (const IMAGE_NT_HEADERS64 *)((const uint8_t *)host + host->e_lfanew);
  if (!render_supported(name, nt)) {
    render_log("DSTRender: unsupported client (timestamp %08lx, image %lx, entry %lx), skipped",
               nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage,
               nt->OptionalHeader.AddressOfEntryPoint);
    return;
  }
  disabled = getenv("DST_RENDERER_DISABLE");
  if (disabled && !strcmp(disabled, "1")) {
    render_log("DSTRender: disabled");
    return;
  }
  render_log("DSTRender: Win64 client 768513, pid %lu", GetCurrentProcessId());
  render_install((uintptr_t)host, render_log);
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved)
{
  (void)reserved;
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    render_init();
  }
  return TRUE;
}
