/* Five fixed 768513 function entries. No runtime instruction relocation,
   executable allocations, or relative reach assumptions. */
extern void dr_original_unload(void *, void *);
extern void dr_original_shutdown(void *);
extern void dr_original_upload(void *, void *, int, const float *);
extern void *dr_original_lookup(void *, void *, void *);
extern DrDraw dr_original_draw;

#define DR_ENTRY(id, callback) \
  { (uintptr_t)dr_original_##id, (uintptr_t)dr_end_##id, &dr_resume_##id, (uintptr_t)callback }
#define DR_RESUME(id) extern const char dr_end_##id[]; uintptr_t dr_resume_##id
DR_RESUME(unload);
DR_RESUME(shutdown);
DR_RESUME(upload);
DR_RESUME(lookup);
DR_RESUME(draw);

static const struct {
  uintptr_t begin, end;
  uintptr_t *resume;
  uintptr_t callback;
} dr_entries[] = {
  DR_ENTRY(unload, dr_mesh_unload_hook),
  DR_ENTRY(shutdown, dr_mesh_shutdown_hook),
  DR_ENTRY(upload, dr_mesh_upload_hook),
  DR_ENTRY(lookup, dr_mesh_fast_hook),
  DR_ENTRY(draw, dr_draw_anim_frame_hook),
};
#undef DR_ENTRY
#undef DR_RESUME
_Static_assert(DR_COUNT(dr_entries) == DR_COUNT(dr_animation_entries), "animation entry count");

static int dr_install_entries(void)
{
  uint8_t redirects[DR_COUNT(dr_entries)][16] = {0};
  for (size_t i = 0; i < DR_COUNT(dr_entries); ++i) {
    const DrRenderCheck *p = &dr_animation_entries[i];
    size_t n = dr_entries[i].end - dr_entries[i].begin;
    if (n < 14 || n > sizeof(p->sig) ||
        memcmp((const void *)dr_entries[i].begin, p->sig, n)) {
      if (dr_log) dr_log("DSTRender: incompatible assembly for %s", p->name);
      return 0;
    }
    if (!dr_match(p->rva, p->sig, sizeof(p->sig), p->name)) return 0;
    *dr_entries[i].resume = dr_base + p->rva + n;
    /* jmp [rip + 0] followed by the absolute address of the callback. */
    redirects[i][0] = 0xff;
    redirects[i][1] = 0x25;
    memcpy(redirects[i] + 6, &dr_entries[i].callback, 8);
    memset(redirects[i] + 14, 0x90, n - 14);
  }
  g_mesh_unload = dr_original_unload;
  g_mesh_shutdown = dr_original_shutdown;
  g_mesh_upload = dr_original_upload;
  g_mesh_fast = dr_original_lookup;
  g_orig_draw_anim_frame = dr_original_draw;
  for (size_t i = 0; i < DR_COUNT(dr_entries); ++i) {
    const DrRenderCheck *p = &dr_animation_entries[i];
    if (!dr_change_code(p->rva, p->sig, sizeof(p->sig), redirects[i],
                        dr_entries[i].end - dr_entries[i].begin, p->name)) {
      while (i) {
        --i;
        p = &dr_animation_entries[i];
        size_t n = dr_entries[i].end - dr_entries[i].begin;
        if (!dr_change_code(p->rva, redirects[i], n, p->sig, n, p->name) && dr_log)
          dr_log("DSTRender: failed to restore %s", p->name);
      }
      return 0;
    }
  }
  return 1;
}

/* Depth and stencil are resource IDs. Only the manager's deferred release
   may delete their GL names. Preserve both manager calls and invalidations. */
static int dr_install_renderbuffer_release(void)
{
  uintptr_t retire = dr_base + DR_RB_RETIRE;
  uint8_t replacement[sizeof(dr_primary_release)];
  if (!dr_match(DR_RB_VTABLE + 2*sizeof(uintptr_t), &retire, sizeof(retire), "Retire") ||
      !dr_check_all(dr_renderbuffer_checks, DR_COUNT(dr_renderbuffer_checks))) return 0;
  memcpy(replacement, dr_primary_release, sizeof(replacement));
  memset(replacement + 18, 0x90, 5);
  memset(replacement + 69, 0x90, 5);
  return dr_change_code(DR_PRIMARY_RELEASE_RVA, dr_primary_release, sizeof(replacement),
                        replacement, sizeof(replacement), "RenderbufferRelease");
}

static int dr_option(const char *name)
{
  const char *value = getenv(name);
  return !value || strcmp(value, "0") != 0;
}

static int dr_install_mesh(void)
{
  if (!dr_check_all(dr_mesh_checks, DR_COUNT(dr_mesh_checks))) return 0;
  g_mesh_symbol_effects = dr_option("DST_RENDERER_ANIM_SYMBOL_EFFECTS");
  g_mesh_children = dr_option("DST_RENDERER_ANIM_CHILDREN");
  g_mesh_siblings = g_mesh_children && dr_option("DST_RENDERER_ANIM_SIBLINGS");
  g_mesh_sets = dr_mesh_capacity(getenv("DST_RENDERER_ANIM_MESH_ENTRIES")) / DR_MESH_WAYS;
  g_mesh_page_limit = dr_mesh_page_limit(getenv("DST_RENDERER_ANIM_MESH_PAGES"));
  int passes = dr_check_all(dr_mesh_pass_checks, DR_COUNT(dr_mesh_pass_checks));
  int fade = passes && dr_check_all(dr_mesh_stencil_checks, DR_COUNT(dr_mesh_stencil_checks));
  g_mesh_skip_transparent = passes && dr_option("DST_RENDERER_ANIM_SKIP_TRANSPARENT");
  g_mesh_stencil = fade && dr_option("DST_RENDERER_ANIM_STENCIL");
  g_mesh_composite = fade && dr_option("DST_RENDERER_ANIM_COMPOSITE");
  g_mesh_set_stencil = fade ? (void *)(dr_base + DR_MESH_RVA_SET_STENCIL) : NULL;

  g_mesh_bind_vertices = (void *)(dr_base + DR_MESH_RVA_BIND_VERTICES);
  g_mesh_api.can_upload = (void *)(dr_base + DR_MESH_RVA_CAN_UPLOAD);
  g_mesh_api.resource = (void *)(dr_base + DR_MESH_RVA_RESOURCE);
  g_mesh_api.symbol = (void *)(dr_base + DR_MESH_RVA_SYMBOL);
  g_mesh_api.matrix = (void *)(dr_base + DR_MESH_RVA_MATRIX);
  g_mesh_api.create = (void *)(dr_base + DR_MESH_RVA_CREATE);
  g_mesh_api.release = (void *)(dr_base + DR_MESH_RVA_RELEASE);
  g_mesh_api.push = (void *)(dr_base + DR_MESH_RVA_PUSH);
  g_mesh_api.colour = (void *)(dr_base + DR_MESH_RVA_COLOUR);
  g_mesh_api.push_matrix = (void *)(dr_base + DR_MESH_RVA_PUSH_MATRIX);
  g_mesh_api.textures = (void *)(dr_base + DR_MESH_RVA_TEXTURES);
  g_mesh_api.bind_texture = (void *)(dr_base + DR_MESH_RVA_BIND_TEXTURE);
  g_mesh_api.filter = (void *)(dr_base + DR_MESH_RVA_FILTER);
  g_mesh_api.draw = (void *)(dr_base + DR_MESH_RVA_DRAW);
  g_mesh_api.pop = (void *)(dr_base + DR_MESH_RVA_POP);
  g_mesh_api.shader = (const uint32_t *)(dr_base + DR_MESH_RVA_SHADER);
  g_mesh_api.bloom_shader = (const uint32_t *)(dr_base + DR_MESH_RVA_BLOOM_SHADER);
  g_mesh_api.tick = (const uint32_t *)(dr_base + DR_MESH_RVA_TICK);
  g_mesh_api.draws = (uint32_t *)(dr_base + DR_MESH_RVA_DRAWS);

  if (!dr_install_entries()) return 0;
  g_mesh_enabled = 1;
  if (g_mesh_siblings && dr_option("DST_RENDERER_ANIM_CHILD_ADVANCE")) {
    g_mesh_child_advance = dr_install_child_advance();
    dr_log("AnimMeshCache child_advance=%s", g_mesh_child_advance ? "ON" : "SKIP");
  }
  return 1;
}

static void render_install(uintptr_t base, void (*log_line)(const char *, ...))
{
  LARGE_INTEGER hz;
  dr_base = base;
  dr_log = log_line;
  int release = dr_option("DST_RENDERER_OPT_RENDERBUFFER_RELEASE");
  int mesh = dr_option("DST_RENDERER_OPT_ANIM_MESH_CACHE");
  int fixed = release && dr_install_renderbuffer_release();
  int enabled = 0;
  if (mesh && QueryPerformanceFrequency(&hz) && hz.QuadPart > 0) {
    dr_frequency = hz.QuadPart;
    enabled = dr_install_mesh();
  }
  dr_log("DSTRender: AnimMeshCache=%s RenderbufferRelease=%s",
         mesh ? (enabled ? "ON" : "SKIP") : "OFF",
         release ? (fixed ? "ON" : "SKIP") : "OFF");
}
