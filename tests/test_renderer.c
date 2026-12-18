#define STARVEJIT_WIN64_CLI_UNIT_TEST 1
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
  nt.FileHeader.TimeDateStamp = SJ_RENDER_TIMESTAMP;
  nt.OptionalHeader.SizeOfImage = SJ_RENDER_IMAGE_SIZE;
  nt.OptionalHeader.AddressOfEntryPoint = SJ_RENDER_ENTRY_POINT;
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

int main(void)
{
  test_build();
  test_anim_mesh_cache();
  test_mesh_rectangles();
  test_mesh_children();
  test_mesh_capacity();
  test_renderbuffer_release();
  test_child_patch();
  printf("%u assertions, %u failures\n", assertions, failures);
  return failures != 0;
}
