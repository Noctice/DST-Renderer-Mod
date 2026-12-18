#define DR_TEST 1
#include "../src/dst_renderer.c"

static unsigned assertions, failures;
#define CHECK(expr) do { \
  ++assertions; \
  if (!(expr)) { \
    fprintf(stderr, "%s:%d failed: %s\n", __FILE__, __LINE__, #expr); \
    ++failures; \
  } \
} while (0)
#define CHECK_EQ(x, y) CHECK((long long)(x) == (long long)(y))
#define MOCK_QPC_FREQ 10000000LL
#include "anim_mesh_tests.inc"

static void test_build(void)
{
  IMAGE_NT_HEADERS64 nt = {0};
  const wchar_t *client = L"dontstarve_steam_x64.exe";
  nt.Signature = IMAGE_NT_SIGNATURE;
  nt.FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
  nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
  nt.FileHeader.TimeDateStamp = DR_RENDER_TIMESTAMP;
  nt.OptionalHeader.SizeOfImage = DR_RENDER_IMAGE_SIZE;
  nt.OptionalHeader.AddressOfEntryPoint = DR_RENDER_ENTRY_POINT;
  CHECK(render_supported(client, &nt));
  CHECK(!render_supported(L"dontstarve_dedicated_server_nullrenderer_x64.exe", &nt));
  nt.OptionalHeader.AddressOfEntryPoint++;
  CHECK(!render_supported(client, &nt));
  nt.OptionalHeader.AddressOfEntryPoint--;
  nt.OptionalHeader.SizeOfImage++;
  CHECK(!render_supported(client, &nt));
  nt.OptionalHeader.SizeOfImage--;
  nt.FileHeader.TimeDateStamp++;
  CHECK(!render_supported(client, &nt));
  nt.FileHeader.TimeDateStamp--;
  nt.FileHeader.Machine = IMAGE_FILE_MACHINE_I386;
  CHECK(!render_supported(client, &nt));
}

static void test_matrix(void)
{
  float a[16], b[16], expected[16], result[16], alias[16];
  for (int i = 0; i < 16; ++i) {
    a[i] = (i - 5) * .25f;
    b[i] = (i % 5 - 2) * .5f;
  }
  for (int i = 0; i < 16; ++i) {
    float sum = 0;
    for (int k = 0; k < 4; ++k)
      sum += a[(i/4)*4 + k] * b[k*4 + i%4];
    expected[i] = sum;
  }
  CHECK(dr_multiply(result, a, b) == result);
  CHECK(!memcmp(result, expected, sizeof(result)));
  memcpy(alias, a, sizeof(a));
  dr_multiply(alias, alias, b);
  CHECK(!memcmp(alias, expected, sizeof(alias)));
  dr_multiply(b, a, b);
  CHECK(!memcmp(b, expected, sizeof(b)));
}

/* Test all five assembly prefixes and the all-or-nothing entry checks.
   No game code is loaded or executed. */
static void test_entries(void)
{
  uint8_t *image = VirtualAlloc(NULL, DR_RENDER_IMAGE_SIZE,
                               MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  CHECK(image != NULL);
  if (!image) return;
  dr_base = (uintptr_t)image;
  for (size_t i = 0; i < DR_COUNT(dr_entries); ++i) {
    const DrRenderCheck *p = &dr_animation_entries[i];
    size_t len = dr_entries[i].end - dr_entries[i].begin;
    CHECK(len >= 14 && len <= 16);
    CHECK(len <= 16 && !memcmp(p->sig, (void *)dr_entries[i].begin, len));
    memcpy(image + p->rva, p->sig, sizeof(p->sig));
  }
  for (size_t i = 0; i < DR_COUNT(dr_entries); ++i) {
    uint8_t *last = image + dr_animation_entries[i].rva + 15;
    *last ^= 1;
    CHECK(!dr_install_entries());
    *last ^= 1;
    CHECK(dr_check_all(dr_animation_entries, DR_COUNT(dr_animation_entries)));
  }
  CHECK(dr_install_entries());
  for (size_t i = 0; i < DR_COUNT(dr_entries); ++i) {
    const DrRenderCheck *p = &dr_animation_entries[i];
    const uint8_t *site = image + p->rva;
    CHECK(site[0] == 0xff && site[1] == 0x25);
    CHECK(dr_mesh_ptr(site, 6) == dr_entries[i].callback);
    CHECK(*dr_entries[i].resume == (uintptr_t)site + dr_entries[i].end - dr_entries[i].begin);
  }
  CHECK(!dr_install_entries());
  dr_base = 0;
  CHECK(VirtualFree(image, 0, MEM_RELEASE));
}

int main(void)
{
  test_build();
  test_matrix();
  test_anim_mesh_cache();
  test_mesh_rectangles();
  test_mesh_children();
  test_mesh_capacity();
  test_renderbuffer_release();
  test_child_patch();
  test_entries();
  printf("%u assertions, %u failures\n", assertions, failures);
  return failures != 0;
}
