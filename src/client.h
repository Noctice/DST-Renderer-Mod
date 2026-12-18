/* Shared Win64 client data and renderer helpers. */
typedef struct {
  const char *name;
  uint32_t rva;
  uint8_t sig[16];
} DrRenderCheck;

#include "profile_768513.h"

#define DR_COUNT(a) (sizeof(a) / sizeof((a)[0]))
static uintptr_t dr_base;
static void (*dr_log)(const char *, ...);
static int64_t dr_frequency;
#ifdef DR_TEST
static int dr_test_clock_override;
static int64_t dr_test_clock_now;
#endif

static int64_t dr_qpc_now(void)
{
#ifdef DR_TEST
  if (dr_test_clock_override) return dr_test_clock_now;
#endif
  LARGE_INTEGER sample;
  QueryPerformanceCounter(&sample);
  return sample.QuadPart;
}

/* Four output columns in parallel. Stage the result so either input may
   alias the destination. Preserve DST's left-to-right accumulation order. */
static float *dr_multiply(float *out, const float *left, const float *right)
{
  float result[16];
  for (int row = 0; row < 16; row += 4) {
    __m128 sum = _mm_mul_ps(_mm_set1_ps(left[row]), _mm_loadu_ps(right));
    for (int k = 1; k < 4; ++k) {
      __m128 term = _mm_mul_ps(_mm_set1_ps(left[row+k]), _mm_loadu_ps(right + k*4));
      sum = _mm_add_ps(sum, term);
    }
    _mm_storeu_ps(result + row, sum);
  }
  return memcpy(out, result, sizeof(result));
}

/* Win64 stores arguments 5..26 in pointer-sized stack slots. */
typedef void DrDraw(void *, const uint8_t *, uintptr_t, uintptr_t,
                    uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                    uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                    uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                    uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                    uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                    uintptr_t, uintptr_t);
static DrDraw *g_orig_draw_anim_frame;

static int dr_match(uint32_t rva, const void *signature, size_t size, const char *name)
{
  if (rva < DR_RENDER_IMAGE_SIZE && size <= DR_RENDER_IMAGE_SIZE - rva &&
      !memcmp((const void *)(dr_base + rva), signature, size))
    return 1;
  if (dr_log) dr_log("DSTRender: %s signature mismatch at 0x%x", name, rva);
  return 0;
}

static int dr_check_all(const DrRenderCheck *checks, size_t count)
{
  for (size_t i = 0; i < count; ++i)
    if (!dr_match(checks[i].rva, checks[i].sig, sizeof(checks[i].sig), checks[i].name))
      return 0;
  return 1;
}

/* Only used before DST starts. Never span differently protected pages.
   Revalidate ownership on both installation and rollback. */
static int dr_change_code(uint32_t rva, const uint8_t *expected, size_t checked,
                          const uint8_t *bytes, size_t size, const char *name)
{
  DWORD protection, ignored;
  void *address = (void *)(dr_base + rva);
  if (!size || size > checked || !dr_match(rva, expected, checked, name) ||
      (rva & 4095u) + size > 4096u)
    return 0;
  if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &protection)) {
    if (dr_log) dr_log("DSTRender: cannot update %s (%lu)", name, GetLastError());
    return 0;
  }
  memcpy(address, bytes, size);
  int ok = FlushInstructionCache(GetCurrentProcess(), address, size);
  if (!ok) {
    memcpy(address, expected, size);
    FlushInstructionCache(GetCurrentProcess(), address, size);
  }
  if (!VirtualProtect(address, size, protection, &ignored) && dr_log)
    dr_log("DSTRender: cannot restore protection for %s (%lu)", name, GetLastError());
  return ok;
}
