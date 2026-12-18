/*
** Win64 client only. Offsets refer to the 768513 client.
** Bake the ordinary DrawAnimFrame loop in object space. All renderer calls
** use DST's own resource manager and state stacks, including on cache hits.
*/
#ifndef DR_ANIM_MESH_WIN64_H
#define DR_ANIM_MESH_WIN64_H

#include <math.h>
#include <stddef.h>

typedef struct { float x, y, u, v; } DrMeshVertex;
typedef struct {
  uint8_t (*can_upload)(void);
  void *(*resource)(void *, uint32_t);
  const uint32_t *(*symbol)(void *, const void *, uint32_t);
  void (*matrix)(void *, const uint8_t *, void *, void *, const void *);
  uint32_t (*create)(void *, uint32_t, uint32_t, uint32_t, const void *, int);
  void (*release)(void *, uint32_t);
  void (*push)(void *, uint32_t, uint32_t, const void *);
  void *(*colour)(void *);
  void (*push_matrix)(void *, uint32_t, const void *);
  void (*textures)(void *, void *, uint32_t, uint32_t);
  void (*draw)(void *, const void *, uint32_t, uint32_t, uint32_t);
  void (*pop)(void *, uint32_t);
  const uint32_t *shader, *tick;
  uint32_t *draws;
  void (*bind_texture)(void *, uint32_t, uint32_t);
  void (*filter)(void *, uint32_t, uint32_t, uint32_t, uint32_t);
  const uint32_t *bloom_shader;
} DrMeshRenderer;

#define DR_MESH_DEFAULT_ENTRIES 8192u
#define DR_MESH_WAYS 4u
#define DR_MESH_GPU_LIMIT (64u * 1024u * 1024u)
#define DR_MESH_ELEMENTS 512u
#define DR_MESH_INPUT_VERTICES 65532u
#define DR_MESH_VERTICES 8190u
#define DR_MESH_PAGES 5u
#define DR_MESH_LAYERS 32u
#define DR_MESH_OVERRIDES 32u
#define DR_MESH_CHILD_BYTES 0x120u
#define DR_MESH_IDLE_SECONDS 60

typedef struct {
  uintptr_t build;
  uint32_t from, to;
} DrMeshOverride;

typedef struct {
  uintptr_t frame, build, elements;
  uint32_t source, count;
  LONG generation;
  uint32_t changes, variant, hidden_count, siblings;
  uint32_t hidden[DR_MESH_LAYERS];
  /* Only plain, one-element attachments can use the position list.
  ** They never have symbol overrides, so both keys share the storage. */
  union {
    DrMeshOverride change[DR_MESH_OVERRIDES];
    float xy[DR_MESH_OVERRIDES][2];
  };
} DrMeshKey;

typedef struct {
  float m[16];
  uint32_t first, n, slot;
} DrStencilElement;

typedef struct DrMeshEntry {
  DrStencilElement *stencil; /* Only materialised on a matching stencil pass. */
  DrMeshKey key;
  uint32_t vbo, vertices, pins;
  float bounds[4]; /* Local-space extent of the baked vertex stream. */
  uint16_t *ends; /* Cumulative vertex counts in draw order. */
  uint32_t drawn, pages;
  uint64_t age;
  int64_t last_use;
  uintptr_t atlas[DR_MESH_PAGES];
  uint8_t span[DR_MESH_PAGES];
  struct DrMeshEntry *older, *newer;
} DrMeshEntry;

typedef struct {
  void *renderer, *manager;
  uint64_t age, hits, uploads, rejected, deferred, saved;
  uint64_t siblings, sibling_groups, skipped_preparations;
  uint64_t parents, children, segments, anchors;
  uint64_t effect_frames, effect_ranges, effect_elements;
  uint64_t composite_passes, composite_fallback;
  uint64_t skipped_colour_passes, stencil_passes, stencil_fallback;
  int64_t stencil_saved, composite_saved;
  uint32_t stencil_bytes, peak_stencil_bytes;
  unsigned checked_program;
  LONG checked_generation;
  int stock_world;
  uint32_t end_bytes, peak_end_bytes;
  uint32_t largest_count, largest_input, largest_output;
  uint32_t tick;
  int64_t spent;
  int64_t now;
  uint32_t gpu_bytes, peak_bytes, live, peak_live;
  uint64_t replacements, budget_evictions;
  uint64_t expired, dual, over_limit, wide[3], wide_fallback;
  DrMeshEntry (*sets)[DR_MESH_WAYS];
  DrMeshEntry *oldest, *newest;
  DrMeshVertex scratch[DR_MESH_VERTICES];
} DrMeshCache;

static DrMeshRenderer g_mesh_api;
static DrMeshCache g_mesh;
static uint32_t g_mesh_sets = DR_MESH_DEFAULT_ENTRIES / DR_MESH_WAYS;
static uint32_t g_mesh_page_limit = DR_MESH_PAGES;
static int g_mesh_children = 1, g_mesh_siblings = 1;
static int g_mesh_child_advance, g_mesh_symbol_effects = 1;
static int g_mesh_skip_transparent;
static void (*g_mesh_set_stencil)(void *, uint32_t, uint32_t, uint32_t);
static int g_mesh_stencil, g_mesh_composite;
enum { DR_MESH_NORMAL, DR_MESH_STENCIL, DR_MESH_COMPOSITE };
#define DR_STENCIL_PLAN_LIMIT (4u * 1024u * 1024u)

/* Use the frame's Element count before resolving visibility or overrides.
** Both passes must make the same decision even on a sparse animation. */
static int dr_mesh_fade_frame(uint32_t count)
{
  return count > 8 && count <= DR_MESH_ELEMENTS;
}

static uint32_t dr_mesh_page_limit(const char *option)
{
  if (option && option[0] >= '2' && option[0] <= '5' && !option[1])
    return (uint32_t)(option[0] - '0');
  return DR_MESH_PAGES;
}

static uint32_t dr_mesh_capacity(const char *option)
{
  if (option && !strcmp(option, "512")) return 512;
  if (option && !strcmp(option, "4096")) return 4096;
  return DR_MESH_DEFAULT_ENTRIES;
}
static volatile LONG g_mesh_generation;
static volatile LONG g_mesh_enabled;
static void (*g_mesh_upload)(void *, void *, int, const float *);
static void *(*g_mesh_fast)(void *, void *, void *);
static void (*g_mesh_unload)(void *, void *);
static void (*g_mesh_shutdown)(void *);

/* MurmurHash3 fmix32 (Austin Appleby, public domain). Hashes select a
   set only. Hits still require the complete frame key to match. */
static inline uint32_t dr_bucket_hash(uint32_t key)
{
  key = (key ^ (key >> 16)) * UINT32_C(0x85ebca6b);
  key = (key ^ (key >> 13)) * UINT32_C(0xc2b2ae35);
  return key ^ (key >> 16);
}

static uint32_t dr_mesh_u32(const void *p, size_t offset)
{
  uint32_t value;
  memcpy(&value, (const uint8_t *)p + offset, sizeof(value));
  return value;
}

static uintptr_t dr_mesh_ptr(const void *p, size_t offset)
{
  uintptr_t value;
  memcpy(&value, (const uint8_t *)p + offset, sizeof(value));
  return value;
}

#include "atlas.h"

/* Keep the draw's lighting and colour out of the geometry key. A symbol
** can change these in place, with or without an OverrideSymbol. */
typedef struct {
  uint32_t symbol;
  float params[3];
  void *colour;
} DrMeshEffect;

typedef struct {
  uint32_t count;
  DrMeshEffect items[DR_MESH_OVERRIDES];
} DrMeshEffects;

/* 0xdd2dd..0xdd398 compares the final three floats bit for bit.
** The symbol light is a lower bound. The bloom bit tests a18. */
static void dr_mesh_effect(DrMeshEffects *fx, const uint8_t *node,
                           const void *params, uint8_t bloom)
{
  DrMeshEffect *item = &fx->items[fx->count];
  uint8_t flags = node[0x28];
  memcpy(item->params, params, sizeof(item->params));
  if (flags & 4) {
    float light = node[0x29] / 255.f;
    if (!(item->params[1] > light)) item->params[1] = light;
  }
  if ((flags & 2) && bloom) item->params[2] = 0.f;
  item->colour = flags & 8 ? (void *)(node+0x2c) : NULL;
  if (!item->colour && !memcmp(item->params, params, sizeof(item->params))) return;
  item->symbol = dr_mesh_u32(node, 0x18);
  ++fx->count;
}

/* In-order snapshot of the symbol map read by 0xdd135. Hidden symbols
** skip both geometry and children before any other flag takes effect. */
static int dr_mesh_overrides(DrMeshKey *key, const void *map, DrMeshEffects *fx,
                             const void *params, uint8_t bloom)
{
  const uint8_t *stack[DR_MESH_OVERRIDES], *head, *node;
  uintptr_t count = dr_mesh_ptr(map, 16);
  unsigned depth = 0, visited = 0;
  fx->count = 0;
  key->changes = key->variant = 0;
  if (!count) return 1;
  if (count > DR_MESH_OVERRIDES) return 0;
  head = (const uint8_t *)dr_mesh_ptr(map, 8);
  if (!head) return 0;
  node = (const uint8_t *)dr_mesh_ptr(head, 8);
  while (node != head || depth) {
    uint8_t flags;
    while (node != head) {
      if (!node || depth + visited >= count) return 0;
      stack[depth++] = node;
      node = (const uint8_t *)dr_mesh_ptr(node, 0);
    }
    node = stack[--depth];
    ++visited;
    flags = node[0x28];
    if (!(flags & 1)) {
      if ((flags & 0xe0) || (!g_mesh_symbol_effects && flags != 0x10)) return 0;
      if (flags & 0x0e) dr_mesh_effect(fx, node, params, bloom);
    }
    if (flags & 0x11) {
      DrMeshOverride *item = &key->change[key->changes++];
      item->from = dr_mesh_u32(node, 0x18);
      if (flags & 1) {
        item->build = 0;
        item->to = 0;
      } else {
        item->build = dr_mesh_ptr(node, 0x80);
        item->to = dr_mesh_u32(node, 0x98);
        if (!item->build) return 0;
      }
      key->variant = dr_bucket_hash(key->variant ^ item->from ^ dr_bucket_hash(item->to)
                                 ^ (uint32_t)(item->build >> 3));
    }
    node = (const uint8_t *)dr_mesh_ptr(node, 16);
  }
  return visited == count;
}

/* 0xdd093 searches a sorted vector of 16-byte layer identifiers, testing
** only the leading hash. Snapshot the values even for the default SNOW
** layer. The engine can change the vector contents without reallocating. */
static int dr_mesh_layers(DrMeshKey *key, const void *layers)
{
  uintptr_t begin = dr_mesh_ptr(layers, 8), end = dr_mesh_ptr(layers, 16);
  uint32_t i;
  if (end < begin || end - begin > DR_MESH_LAYERS * 16 ||
      (end - begin) % 16 || (!begin && end)) return 0;
  key->hidden_count = (uint32_t)((end - begin) / 16);
  for (i = 0; i < key->hidden_count; ++i) {
    key->hidden[i] = dr_mesh_u32((const void *)begin, 16*i);
    if (i && key->hidden[i-1] >= key->hidden[i]) return 0;
    key->variant = dr_bucket_hash(key->variant ^ key->hidden[i]);
  }
  return 1;
}

/* Loader threads own the Build uploads. Keep an immutable packed copy,
** pinned during baking only. No renderer or engine calls under this lock. */
#define DR_SOURCE_LIMIT (64u * 1024u * 1024u)
#define DR_SOURCE_BUCKETS 1024u
typedef struct DrMeshSource {
  struct DrMeshSource *next;
  uintptr_t build, manager;
  uint32_t id, count, refs, compact;
  DrMeshVertex vertices[];
} DrMeshSource;

static SRWLOCK g_source_lock = SRWLOCK_INIT;
static DrMeshSource *g_sources[DR_SOURCE_BUCKETS];
static size_t g_source_bytes, g_source_peak;
static uint32_t g_source_skipped;

static DrMeshSource **dr_source_find(uintptr_t build)
{
  unsigned h = dr_bucket_hash((uint32_t)(build >> 3)) & (DR_SOURCE_BUCKETS - 1);
  DrMeshSource **p = &g_sources[h];
  while (*p && (*p)->build != build) p = &(*p)->next;
  return p;
}

static void dr_source_drop(DrMeshSource *s)
{
  if (--s->refs == 0) {
    g_source_bytes -= sizeof(*s) + (s->compact ? s->count/3 : s->count) * sizeof(DrMeshVertex);
    free(s);
  }
}

static void dr_source_remove(DrMeshSource **p)
{
  DrMeshSource *s = *p;
  *p = s->next;
  dr_source_drop(s);
}

static DrMeshVertex dr_mesh_pack(const float *v)
{
  return (DrMeshVertex){v[0], v[1], v[3] + 2.f*v[5], v[4]};
}

/* Standard Build quads are two triangles ABC, BDC. Only store A and D
** when all six packed vertices can be recovered exactly, including UV. */
static void dr_mesh_expand(DrMeshVertex *q, DrMeshVertex a, DrMeshVertex d)
{
  q[0] = a;
  q[1] = q[3] = (DrMeshVertex){d.x, a.y, d.u, a.v};
  q[2] = q[5] = (DrMeshVertex){a.x, d.y, a.u, d.v};
  q[4] = d;
}

#include "fade.h"

static int dr_mesh_quads(const float *raw, int count)
{
  if (count % 6) return 0;
  for (; count; count -= 6, raw += 36) {
    DrMeshVertex q[6];
    int j;
    dr_mesh_expand(q, dr_mesh_pack(raw), dr_mesh_pack(raw + 24));
    for (j = 1; j < 6; ++j) {
      DrMeshVertex v = dr_mesh_pack(raw + j*6);
      if (memcmp(&v, &q[j], sizeof(v))) return 0;
    }
  }
  return 1;
}

/* Both Build loaders pass x,y,z,u,v,atlas to 0x179f20. Its input stays
** live through the following secondary-stream upload. Mirror its POS2D_UV
** conversion without requesting or accessing the native FastAnim shadow. */
static void dr_mesh_upload_hook(void *build, void *renderer, int count, const float *raw)
{
  DrMeshSource **p, *s = NULL;
  uintptr_t manager;
  uint32_t id;
  size_t bytes;
  int i, compact;
  g_mesh_upload(build, renderer, count, raw);
  if (!g_mesh_enabled) return;
  manager = dr_mesh_ptr(renderer, 0x1a8);
  id = dr_mesh_u32(build, 0x80);
  compact = raw && count > 0 && (size_t)count <= DR_SOURCE_LIMIT / sizeof(DrMeshVertex) &&
            dr_mesh_quads(raw, count);
  AcquireSRWLockExclusive(&g_source_lock);
  p = dr_source_find((uintptr_t)build);
  if (*p) {
    dr_source_remove(p);
    InterlockedIncrement(&g_mesh_generation); /* Even if the ID is reused. */
  }
  /* Ignore Builds exceeding the sampler budget. Some loaders finish the texture
  ** vector later, so an empty vector is rechecked at draw time. */
  if (manager && id != UINT32_MAX && raw && count > 0 &&
      dr_mesh_ptr(build, 0x60) - dr_mesh_ptr(build, 0x58) <= 4*DR_MESH_PAGES) {
    bytes = sizeof(*s) + (size_t)(compact ? count/3 : count) * sizeof(DrMeshVertex);
    if (bytes <= DR_SOURCE_LIMIT - g_source_bytes) s = malloc(bytes);
    if (s) {
      s->build = (uintptr_t)build;
      s->manager = manager;
      s->id = id;
      s->count = (uint32_t)count;
      s->refs = 1;
      s->compact = compact;
      if (compact) {
        for (i = 0; i < count/3; i += 2, raw += 36) {
          s->vertices[i] = dr_mesh_pack(raw);
          s->vertices[i+1] = dr_mesh_pack(raw + 24);
        }
      } else {
        for (i = 0; i < count; ++i, raw += 6)
          s->vertices[i] = dr_mesh_pack(raw);
      }
      s->next = NULL;
      *p = s;
      g_source_bytes += bytes;
      if (g_source_bytes > g_source_peak) g_source_peak = g_source_bytes;
    } else {
      ++g_source_skipped;
    }
  }
  ReleaseSRWLockExclusive(&g_source_lock);
}

/* NULL selects the stock per-element loop for every unsupported draw.
** Stay transparent if installation of DrawAnimFrame did not finish. */
static void *dr_mesh_fast_hook(void *build, void *anim, void *renderer)
{
  return g_mesh_enabled ? NULL : g_mesh_fast(build, anim, renderer);
}

/* Invalidate frame pointers even for animation-only assets. Only the
** owner releases the Build. GPU resources stay on the renderer thread. */
static void dr_mesh_unload_hook(void *manager, void *asset)
{
  if (g_mesh_enabled) {
    uintptr_t build = asset ? dr_mesh_ptr(asset, 0x50) : 0;
    AcquireSRWLockExclusive(&g_source_lock);
    if (build && dr_mesh_ptr((void *)build, 0) == (uintptr_t)asset) {
      DrMeshSource **p = dr_source_find(build);
      if (*p) dr_source_remove(p);
    }
    InterlockedIncrement(&g_mesh_generation);
    ReleaseSRWLockExclusive(&g_source_lock);
  }
  g_mesh_unload(manager, asset);
}

/* One global LRU orders both idle expiry and the independent byte limit.
** The four-way index still bounds the work on every draw. */
static void dr_mesh_unlink(DrMeshEntry *e)
{
  if (e->older) e->older->newer = e->newer;
  else g_mesh.oldest = e->newer;
  if (e->newer) e->newer->older = e->older;
  else g_mesh.newest = e->older;
  e->older = e->newer = NULL;
}

static void dr_mesh_touch(DrMeshEntry *e)
{
  if (g_mesh.newest != e) {
    if (e->age) dr_mesh_unlink(e);
    e->older = g_mesh.newest;
    if (e->older) e->older->newer = e;
    else g_mesh.oldest = e;
    g_mesh.newest = e;
  }
  e->age = ++g_mesh.age;
  e->last_use = g_mesh.now;
}

static void dr_mesh_discard(DrMeshEntry *e)
{
  if (e->age) dr_mesh_unlink(e);
  if (e->stencil) {
    g_mesh.stencil_bytes -= e->drawn * sizeof(*e->stencil);
    free(e->stencil);
    e->stencil = NULL;
  }
  if (e->ends) {
    g_mesh.end_bytes -= e->key.count * sizeof(*e->ends);
    free(e->ends);
    e->ends = NULL;
  }
  if (e->vertices) {
    if (dr_mesh_u32(g_mesh.renderer, 0x10) == e->vbo)
      *(uint32_t *)((uint8_t *)g_mesh.renderer + 0x10) = UINT32_MAX;
    g_mesh_api.release(g_mesh.manager, e->vbo);
    g_mesh.gpu_bytes -= e->vertices * sizeof(DrMeshVertex);
    --g_mesh.live;
    e->vertices = 0;
  }
  e->age = 0;
}

/* Bound cleanup even after a long pause. Only the owning renderer can
** delete buffers. Stop at the first recently used entry. */
static void dr_mesh_maintain(void *renderer)
{
  unsigned i;
  if (!g_mesh.renderer || renderer != g_mesh.renderer || g_mesh.tick == *g_mesh_api.tick ||
      !g_mesh_api.can_upload() || (void *)dr_mesh_ptr(renderer, 0x1a8) != g_mesh.manager)
    return;
  g_mesh.tick = *g_mesh_api.tick;
  g_mesh.spent = 0;
  g_mesh.now = dr_qpc_now();
  for (i = 0; i < 32 && g_mesh.oldest; ++i) {
    DrMeshEntry *e = g_mesh.oldest;
    if (e->pins || g_mesh.now - e->last_use < DR_MESH_IDLE_SECONDS*dr_frequency) break;
    if (e->vertices) ++g_mesh.expired;
    dr_mesh_discard(e);
  }
}

/* Release CPU copies at shutdown. Only the renderer
** shutdown hook may release VBOs, framebuffers and shader programs. */
static void dr_mesh_clear_sources(void)
{
  unsigned i;
  size_t peak;
  uint32_t skipped;
  AcquireSRWLockExclusive(&g_source_lock);
  for (i = 0; i < DR_SOURCE_BUCKETS; ++i)
    while (g_sources[i]) dr_source_remove(&g_sources[i]);
  InterlockedIncrement(&g_mesh_generation);
  peak = g_source_peak;
  skipped = g_source_skipped;
  g_source_peak = g_source_bytes;
  g_source_skipped = 0;
  ReleaseSRWLockExclusive(&g_source_lock);
  if (dr_log)
    dr_log("AnimMeshCache source_peak_bytes=%llu skipped=%u",
              (unsigned long long)peak, (unsigned)skipped);
}

static void dr_mesh_shutdown_hook(void *renderer)
{
  if (g_mesh_enabled) dr_mesh_clear_sources();
  if (renderer == g_mesh.renderer) {
    if (dr_log)
      dr_log("AnimMeshCache skip_transparent=%d skipped_colour_passes=%llu",
                g_mesh_skip_transparent, (unsigned long long)g_mesh.skipped_colour_passes);
    if (dr_log)
      dr_log("AnimMeshCache symbol_effects=%d effect_frames=%llu effect_ranges=%llu effect_elements=%llu",
                g_mesh_symbol_effects, (unsigned long long)g_mesh.effect_frames,
                (unsigned long long)g_mesh.effect_ranges, (unsigned long long)g_mesh.effect_elements);
    if (dr_log)
      dr_log("AnimMeshCache parents=%llu child_meshes=%llu ranges=%llu anchors=%llu peak_offsets=%u",
                (unsigned long long)g_mesh.parents, (unsigned long long)g_mesh.children,
                (unsigned long long)g_mesh.segments, (unsigned long long)g_mesh.anchors,
                g_mesh.peak_end_bytes);
    if (dr_log)
      dr_log("AnimMeshCache sibling_groups=%llu grouped_children=%llu skipped_preparations=%llu",
                (unsigned long long)g_mesh.sibling_groups, (unsigned long long)g_mesh.siblings,
                (unsigned long long)g_mesh.skipped_preparations);
    if (g_mesh_composite && dr_log)
      dr_log("AnimMeshCache composite_passes=%llu composite_saved=%lld composite_fallback=%llu",
                (unsigned long long)g_mesh.composite_passes, (long long)g_mesh.composite_saved,
                (unsigned long long)g_mesh.composite_fallback);
    if (g_mesh_stencil && dr_log)
      dr_log("AnimMeshCache stencil_passes=%llu stencil_saved=%lld stencil_fallback=%llu peak_stencil_plan_bytes=%u",
                (unsigned long long)g_mesh.stencil_passes, (long long)g_mesh.stencil_saved,
                (unsigned long long)g_mesh.stencil_fallback, g_mesh.peak_stencil_bytes);
    dr_stencil_reset();
    dr_mesh_program_reset(&g_mesh_programs[0]);
    dr_mesh_program_reset(&g_mesh_programs[1]);
    if (dr_log)
      dr_log("AnimMeshCache pages3=%llu pages4=%llu pages5=%llu shader_fallback=%llu",
                (unsigned long long)g_mesh.wide[0], (unsigned long long)g_mesh.wide[1],
                (unsigned long long)g_mesh.wide[2], (unsigned long long)g_mesh.wide_fallback);
    while (g_mesh.oldest) dr_mesh_discard(g_mesh.oldest);
    free(g_mesh.sets);
    if (dr_log)
      dr_log("AnimMeshCache capacity=%u peak_buffers=%u peak_vertex_bytes=%u replacements=%llu budget_evictions=%llu",
                g_mesh_sets * DR_MESH_WAYS, g_mesh.peak_live, g_mesh.peak_bytes,
                (unsigned long long)g_mesh.replacements, (unsigned long long)g_mesh.budget_evictions);
    if (dr_log)
      dr_log("AnimMeshCache dual_draws=%llu over_limit=%llu expired_buffers=%llu",
                (unsigned long long)g_mesh.dual, (unsigned long long)g_mesh.over_limit,
                (unsigned long long)g_mesh.expired);
    if (dr_log)
      dr_log("AnimMeshCache largest frame: elements=%u input_vertices=%u output_vertices=%u",
                g_mesh.largest_count, g_mesh.largest_input, g_mesh.largest_output);
    if (dr_log)
      dr_log("AnimMeshCache uploads=%llu hits=%llu rejected=%llu deferred=%llu saved_draws=%llu",
                (unsigned long long)g_mesh.uploads, (unsigned long long)g_mesh.hits,
                (unsigned long long)g_mesh.rejected, (unsigned long long)g_mesh.deferred,
                (unsigned long long)g_mesh.saved);
    memset(&g_mesh, 0, sizeof(g_mesh));
  }
  g_mesh_shutdown(renderer);
}

/* Fill trimmed transparent corners only inside a single symbol frame.
** Klei's strips overlap slightly in local space (about .003 units).
** Require a common affine UV mapping and no other atlas allocation
** inside the resulting rectangle. Bound the scan work per bake. */
static int dr_mesh_rectangle(const DrMeshSource *src, uint32_t first, uint32_t n,
                             uint32_t *budget, DrMeshVertex box[2])
{
  const DrMeshVertex *p = src->vertices;
  uint32_t i, start = first/3, end = (first+n)/3;
  DrMeshVertex a = p[start], d = p[start+1];
  double sx, sy;
  if (src->count/6 > *budget) return 0;
  *budget -= src->count/6;
  for (i = start; i < end; i += 2) {
    DrMeshVertex l = p[i], r = p[i+1];
    if (!(l.x < r.x && l.y < r.y && 0 <= l.u && l.u < r.u && r.u <= 1 &&
          0 <= r.v && r.v < l.v && l.v <= 1)) return 0;
    if (l.x < a.x) { a.x = l.x; a.u = l.u; }
    if (l.y < a.y) { a.y = l.y; a.v = l.v; }
    if (r.x > d.x) { d.x = r.x; d.u = r.u; }
    if (r.y > d.y) { d.y = r.y; d.v = r.v; }
  }
  if (!(a.u < d.u && d.v < a.v)) return 0;
  sx = ((double)d.x-a.x) / ((double)d.u-a.u);
  sy = ((double)d.y-a.y) / ((double)d.v-a.v);
  for (i = start; i < end; ++i) {
    if (!(fabs((double)p[i].x-a.x - sx*((double)p[i].u-a.u)) <= .005 &&
          fabs((double)p[i].y-a.y - sy*((double)p[i].v-a.v)) <= .005)) return 0;
  }
  for (i = 0; i < src->count/3; i += 2) {
    if (i >= start && i < end) continue;
    if (!((p[i].u <= a.u && p[i+1].u <= a.u) || (p[i].u >= d.u && p[i+1].u >= d.u) ||
          (p[i].v <= d.v && p[i+1].v <= d.v) || (p[i].v >= a.v && p[i+1].v >= a.v)))
      return 0;
  }
  box[0] = a;
  box[1] = d;
  return 1;
}

static int dr_mesh_transform(DrMeshVertex *v, const DrMeshVertex *s, const float *m)
{
  v->x = m[0]*s->x + m[1]*s->y + m[3];
  v->y = m[4]*s->x + m[5]*s->y + m[7];
  v->u = s->u;
  v->v = s->v;
  return isfinite(v->x) && isfinite(v->y) && v->u >= 0 && v->u < 2*DR_MESH_PAGES && isfinite(v->v);
}

typedef struct {
  uint16_t ends[DR_MESH_ELEMENTS];
  DrMeshSource *pinned[DR_MESH_PAGES];
  uintptr_t atlas[DR_MESH_PAGES];
  uint8_t span[DR_MESH_PAGES];
  uint32_t drawn, pages;
} DrMeshBake;

static uint32_t dr_mesh_pages(const void *build)
{
  uintptr_t begin = dr_mesh_ptr(build, 0x58), bytes = dr_mesh_ptr(build, 0x60) - begin;
  return begin && bytes <= 4*DR_MESH_PAGES && !(bytes % 4) ? (uint32_t)(bytes/4) : 0;
}

/* Assign each visible Build a contiguous range in first-use order.
** The slot is the first page, not the Build index. Never split a frame. */
static int dr_mesh_sampler(DrMeshBake *bake, uintptr_t build)
{
  const void *b = (void *)build, *buffer;
  DrMeshSource *s;
  uint32_t slot, pages;
  for (slot = 0; slot < bake->pages; slot += bake->span[slot])
    if (bake->atlas[slot] == build) return (int)slot;
  pages = dr_mesh_pages(b);
  if (!pages || pages > g_mesh_page_limit - slot) {
    ++g_mesh.over_limit;
    return -1;
  }
  AcquireSRWLockExclusive(&g_source_lock);
  s = *dr_source_find(build);
  if (s && s->manager == (uintptr_t)g_mesh.manager && s->id == dr_mesh_u32(b, 0x80)) {
    ++s->refs;
    bake->pinned[slot] = s;
  }
  ReleaseSRWLockExclusive(&g_source_lock);
  if (!bake->pinned[slot]) return -1;
  buffer = g_mesh_api.resource(g_mesh.manager, s->id);
  if (!buffer || dr_mesh_u32(buffer, 12) != sizeof(DrMeshVertex) ||
      dr_mesh_u32(buffer, 20) != 9 || dr_mesh_u32(buffer, 8) != s->count) return -1;
  bake->atlas[slot] = build;
  bake->span[slot] = (uint8_t)pages;
  bake->pages += pages;
  return slot;
}

/* A single attachment vector can contain repeated instances of the same
** static child frame. Concatenate in vector order, translating in the
** anchor's local plane. Common Z and the parent matrix stay per draw. */
static uint32_t dr_mesh_expand_children(const DrMeshKey *key, uint32_t n)
{
  uint32_t i, j;
  if (!n || key->siblings < 2 || key->siblings > DR_MESH_OVERRIDES ||
      n > DR_MESH_VERTICES/key->siblings) return 0;
  for (i = key->siblings; i > 0; --i) {
    DrMeshVertex *out = g_mesh.scratch + (i-1)*n;
    for (j = 0; j < n; ++j) {
      DrMeshVertex v = g_mesh.scratch[j];
      v.x += key->xy[i-1][0];
      v.y += key->xy[i-1][1];
      if (!isfinite(v.x) || !isfinite(v.y)) return 0;
      out[j] = v;
    }
  }
  return key->siblings*n;
}

static uintptr_t dr_mesh_resolve(const DrMeshKey *key, uint32_t *symbol)
{
  for (uint32_t j = 0; j < key->changes; ++j) {
    if (key->change[j].from == *symbol) {
      *symbol = key->change[j].to;
      return key->change[j].build;
    }
  }
  return key->build;
}

/* The +0x84 secondary stream uses a different layout. */
static uint32_t dr_mesh_bake(const DrMeshKey *key, DrMeshBake *bake)
{
  uint32_t i, size, used = 0, input = 0, budget = 65536;
  static const float zero[2] = {0, 0};

  /* Match 0xdd010 traversal. No sorting, including within a single atlas. */
  for (i = key->count; i > 0; --i) {
    const uint8_t *el = (const uint8_t *)key->elements + (i - 1) * 48;
    const uint32_t *range;
    uintptr_t build;
    uint32_t symbol = dr_mesh_u32(el, 16), before = used;
    const DrMeshSource *source;
    const DrMeshVertex *src;
    int sampler;
    uint32_t first, n, j;
    float m[16];
    uint32_t layer = dr_mesh_u32(el, 0);
    bake->ends[key->count-i] = (uint16_t)used;
    for (j = 0; j < key->hidden_count && key->hidden[j] < layer; ++j) {}
    if (j < key->hidden_count && key->hidden[j] == layer) continue;
    build = dr_mesh_resolve(key, &symbol);
    if (!build) continue;
    /* The offset at 0xdc635 depends on the original symbol. */
    if (dr_mesh_u32(el, 16) == 0x64c0fbaf) return 0;
    range = g_mesh_api.symbol((void *)build, &symbol, dr_mesh_u32(el, 32));
    /* Replacement symbols may have holes in their frame ranges. The
    ** stock loop skips these without incrementing the drawn count. */
    if (!range) continue;
    if (dr_mesh_u32((const void *)build, 0x84) != UINT32_MAX && range[5]) return 0;
    sampler = dr_mesh_sampler(bake, build);
    if (sampler < 0) return 0;
    source = bake->pinned[sampler];
    src = source->vertices;
    size = source->count;
    first = range[2];
    n = range[3];
    /* Bound source traversal separately from the fixed output scratch space.
    ** A large symbol can still collapse to one quad. */
    if (!n || n % 3 || first > size || n > size - first || n > DR_MESH_INPUT_VERTICES - input)
      return 0;
    input += n;
    ++bake->drawn;

    /* Use the engine's half-float decode and matrix convention. */
    g_mesh_api.matrix(m, el, NULL, NULL, zero);
    if (source->compact) {
      DrMeshVertex box[2];
      const DrMeshVertex *p = src + first/3;
      if (first % 6 || n % 6) return 0;
      if (n > 6 && dr_mesh_rectangle(source, first, n, &budget, box)) {
        p = box;
        n = 6;
      }
      if (n > DR_MESH_VERTICES - used) return 0;
      for (j = 0; j < n; j += 6, p += 2) {
        DrMeshVertex q[6], *out = g_mesh.scratch + used;
        dr_mesh_expand(q, p[0], p[1]);
        if (!dr_mesh_transform(out, q, m) || !dr_mesh_transform(out+1, q+1, m) ||
            !dr_mesh_transform(out+2, q+2, m) || !dr_mesh_transform(out+4, q+4, m))
          return 0;
        out[3] = out[1];
        out[5] = out[2];
        used += 6;
      }
    } else {
      if (n > DR_MESH_VERTICES - used) return 0;
      for (j = 0; j < n; ++j)
        if (!dr_mesh_transform(&g_mesh.scratch[used++], src+first+j, m)) return 0;
    }
    bake->ends[key->count-i] = (uint16_t)used;
    /* anim.ksh decodes floor(POS2D_UV.z / 2) in the vertex shader. */
    for (j = before; j < used; j += 3) {
      DrMeshVertex *tri = g_mesh.scratch + j;
      unsigned page = (unsigned)(tri[0].u * .5f);
      if (page >= bake->span[sampler] || (unsigned)(tri[1].u * .5f) != page ||
          (unsigned)(tri[2].u * .5f) != page) return 0;
      if (sampler) {
        tri[0].u += 2.f*sampler;
        tri[1].u += 2.f*sampler;
        tri[2].u += 2.f*sampler;
      }
    }
  }
  if (key->siblings) {
    used = dr_mesh_expand_children(key, used);
    if (!used) return 0;
    bake->drawn = key->siblings;
  }
  /* An eligible fade can have just one visible element. Keep that mesh
  ** available even if Bloom asks for it before the world passes. */
  if (bake->drawn < 2 && !(bake->drawn && (g_mesh_stencil || g_mesh_composite) &&
                           dr_mesh_fade_frame(key->count))) return 0;
  if (key->count > g_mesh.largest_count) {
    g_mesh.largest_count = key->count;
    g_mesh.largest_input = input;
    g_mesh.largest_output = used;
  }
  return used;
}

/* Release before upload. Include driver time in the soft construction
** budget even when a new large mesh displaces many tiny meshes. */
static int dr_mesh_make_room(uint32_t vertices, int64_t start)
{
  if (vertices > DR_MESH_VERTICES) return 0;
  while (g_mesh.gpu_bytes + vertices * sizeof(DrMeshVertex) > DR_MESH_GPU_LIMIT) {
    if (!g_mesh.oldest || g_mesh.oldest->pins) return 0;
    if (g_mesh.oldest->vertices) ++g_mesh.budget_evictions;
    dr_mesh_discard(g_mesh.oldest);
    if (g_mesh.spent + dr_qpc_now() - start >= dr_frequency / 2000) {
      ++g_mesh.deferred;
      return 0;
    }
  }
  return 1;
}

static DrMeshEntry *dr_mesh_get(const DrMeshKey *key)
{
  uint32_t hash = dr_bucket_hash((uint32_t)(key->frame >> 3) ^
                              dr_bucket_hash((uint32_t)(key->build >> 3)) ^ key->variant);
  DrMeshEntry *set = g_mesh.sets[hash & (g_mesh_sets - 1)], *slot = NULL;
  size_t variant_bytes = key->siblings ? key->siblings*sizeof(key->xy[0]) :
                                          key->changes*sizeof(DrMeshOverride);
  DrMeshBake bake = {0};
  uint32_t i, vertices, vbo;
  int64_t start;
  for (i = 0; i < DR_MESH_WAYS; ++i) {
    DrMeshEntry *e = &set[i];
    if (e->age && e->key.generation == key->generation &&
        e->key.frame == key->frame && e->key.build == key->build &&
        e->key.elements == key->elements && e->key.source == key->source &&
        e->key.count == key->count && e->key.changes == key->changes &&
        e->key.hidden_count == key->hidden_count && e->key.siblings == key->siblings &&
        !memcmp(e->key.hidden, key->hidden, key->hidden_count*sizeof(uint32_t)) &&
        !memcmp(e->key.change, key->change, variant_bytes)) {
      dr_mesh_touch(e);
      if (!e->vertices) return NULL;  /* Cached unsupported geometry. */
      ++g_mesh.hits;
      return e;
    }
    if (!e->pins && (!slot || e->age < slot->age)) slot = e;
  }

  /* Soft 0.5 ms per native FastAnim tick. A single bake is bounded by
  ** DR_MESH_ELEMENTS and DR_MESH_VERTICES. Never stall waiting for budget. */
  if (!slot || g_mesh.spent >= dr_frequency / 2000) {
    ++g_mesh.deferred;
    return NULL;
  }
  start = dr_qpc_now();
  vertices = dr_mesh_bake(key, &bake);
  AcquireSRWLockExclusive(&g_source_lock);
  for (i = 0; i < DR_MESH_PAGES; ++i)
    if (bake.pinned[i]) dr_source_drop(bake.pinned[i]);
  ReleaseSRWLockExclusive(&g_source_lock);
  if (!bake.atlas[0]) {
    g_mesh.spent += dr_qpc_now() - start;
    return NULL;
  }
  if (key->generation != InterlockedCompareExchange(&g_mesh_generation, 0, 0)) return NULL;
  if (slot->vertices) ++g_mesh.replacements;
  dr_mesh_discard(slot);
  if (!dr_mesh_make_room(vertices, start)) {
    g_mesh.spent += dr_qpc_now() - start;
    return NULL;
  }
  memcpy(&slot->key, key, offsetof(DrMeshKey, hidden) + key->hidden_count*sizeof(uint32_t));
  memcpy(slot->key.change, key->change, variant_bytes);
  memcpy(slot->span, bake.span, sizeof(slot->span));
  slot->drawn = bake.drawn;
  slot->pages = bake.pages;
  memcpy(slot->atlas, bake.atlas, sizeof(slot->atlas));
  if (vertices) {
    vbo = g_mesh_api.create(g_mesh.renderer, 9, vertices, sizeof(DrMeshVertex),
                            g_mesh.scratch, 0);
    /* Upload can change GL_ARRAY_BUFFER and recycle a released handle.
    ** Force the native renderer to rebind before the next submission. */
    *(uint32_t *)((uint8_t *)g_mesh.renderer + 0x10) = UINT32_MAX;
    if (vbo != UINT32_MAX) {
      if ((g_mesh_children || g_mesh_symbol_effects || g_mesh_stencil) && key->count > 1) {
        size_t bytes = key->count * sizeof(*slot->ends);
        slot->ends = malloc(bytes);
        if (slot->ends) {
          memcpy(slot->ends, bake.ends, bytes);
          g_mesh.end_bytes += (uint32_t)bytes;
          if (g_mesh.end_bytes > g_mesh.peak_end_bytes) g_mesh.peak_end_bytes = g_mesh.end_bytes;
        }
      }
      if (g_mesh_composite && dr_mesh_fade_frame(key->count)) {
        float *b = slot->bounds;
        b[0] = b[2] = g_mesh.scratch[0].x;
        b[1] = b[3] = g_mesh.scratch[0].y;
        for (i = 1; i < vertices; ++i) {
          const DrMeshVertex *v = &g_mesh.scratch[i];
          if (v->x < b[0]) b[0] = v->x;
          if (v->x > b[2]) b[2] = v->x;
          if (v->y < b[1]) b[1] = v->y;
          if (v->y > b[3]) b[3] = v->y;
        }
      }
      slot->vbo = vbo;
      slot->vertices = vertices;
      g_mesh.gpu_bytes += vertices * sizeof(DrMeshVertex);
      if (g_mesh.gpu_bytes > g_mesh.peak_bytes) g_mesh.peak_bytes = g_mesh.gpu_bytes;
      if (++g_mesh.live > g_mesh.peak_live) g_mesh.peak_live = g_mesh.live;
      ++g_mesh.uploads;
      if (g_mesh.uploads == 1 && dr_log)
        dr_log("AnimMeshCache first upload: %u elements, %u vertices",
                  (unsigned)key->count, (unsigned)vertices);
    }
  } else {
    ++g_mesh.rejected;
  }
  if (!vertices || slot->vertices) dr_mesh_touch(slot);
  g_mesh.spent += dr_qpc_now() - start;
  return slot->vertices ? slot : NULL;
}

/* Finish lazy loads first. Each stock load can overwrite units 0, 1, 5.
** Bind all extra pages only after restoring the primary Build. */
static int dr_mesh_bind_pages(const DrMeshEntry *e, void *r, void **bound,
                              uint32_t filter, uint32_t mip)
{
  static const uint8_t units[DR_MESH_PAGES] = {0, 1, 5, 6, 7};
  uint32_t handles[DR_MESH_PAGES], i, j;
  void *first = (void *)e->atlas[0];
  if (dr_mesh_pages(first) != e->span[0]) return 0;
  for (i = e->span[0]; i < e->pages; i += e->span[i]) {
    void *b = (void *)e->atlas[i];
    if (dr_mesh_pages(b) != e->span[i]) return 0;
    if (!*((uint8_t *)b + 0xa8)) {
      g_mesh_api.textures(b, r, filter, mip);
      *bound = NULL;
    }
  }
  if (*bound != first) {
    g_mesh_api.textures(first, r, filter, mip);
    *bound = first;
  }
  if (e->pages <= 2 && e->span[0] == e->pages) return 1;
  for (i = 0; i < e->pages; i += e->span[i]) {
    const void *b = (void *)e->atlas[i];
    const void *textures = (void *)dr_mesh_ptr(b, 0x58);
    if (dr_mesh_pages(b) != e->span[i]) return 0;
    for (j = 0; j < e->span[i]; ++j) {
      handles[i+j] = dr_mesh_u32(textures, 4*j);
      if (handles[i+j] == UINT32_MAX) return 0;
    }
  }
  for (i = e->span[0] < 3 ? e->span[0] : 3; i < e->pages; ++i) {
    g_mesh_api.bind_texture(r, units[i], handles[i]);
    g_mesh_api.filter(r, units[i], filter, filter, mip);
  }
  return 1;
}

/* The original renderer issues each attachment immediately after its
** anchor, including anchors with a missing replacement frame. A hidden
** layer/symbol skips both. Hand each anchor back to the original loop
** as a one-element frame. It owns child visibility, mirroring, order,
** colour and offsets. Its recursive calls can still use the cache. */
typedef struct {
  uintptr_t a11, a12, a13, a14, a15, a18, a21, a25, a26;
  int pass;
} DrMeshArgs;

static _Thread_local unsigned g_mesh_depth;

static int dr_mesh_child_mask(const DrMeshKey *k, const void *children, uint8_t *anchor)
{
  const void *head = (const void *)dr_mesh_ptr(children, 8);
  uintptr_t count = dr_mesh_ptr(children, 16);
  uint32_t i, n = 0;
  if (!count) return 0;
  if (!head || count > DR_MESH_ELEMENTS) return -1;
  for (i = 0; i < k->count; ++i) {
    const uint8_t *node = (const uint8_t *)dr_mesh_ptr(head, 8);
    const void *el = (const void *)(k->elements + 48*(k->count-1-i));
    uint32_t sym = dr_mesh_u32(el, 16);
    unsigned depth = 0;
    anchor[i] = 0;
    while (node != head) {
      uint32_t hash;
      if (!node || ++depth > 32 || node[0x49]) return -1;
      hash = dr_mesh_u32(node, 0x18);
      if (hash == sym) {
        if (dr_mesh_ptr(node, 0x30) != dr_mesh_ptr(node, 0x38)) {
          anchor[i] = 1;
          ++n;
        }
        break;
      }
      node = (const uint8_t *)dr_mesh_ptr(node, sym < hash ? 0 : 16);
    }
  }
  return (int)n;
}

/* Mirror 0xdc67b..0xdc6bc and 0xdd426. The child translation is in
** parent element space. The special per-symbol offset is excluded at
** bake time. Each recursion receives its own absolute parent transform. */
static void dr_mesh_child_world(float out[16], const float *world,
                                const float *parent, const float *offset)
{
  float m[16];
  unsigned i;
  memcpy(m, parent, sizeof(m));
  for (i = 0; i < 16; i += 4)
    m[i+3] += parent[i]*offset[0] + parent[i+1]*offset[1] + parent[i+2]*offset[2];
  dr_multiply(out, world, m);
}

/* Scope the vector lookup to one native parent traversal. If the native
** loop cannot advance by a group, next/skip suppress the redundant draws
** one at a time at the recursive entry point. */
typedef struct {
  const void *map;
  uintptr_t next;
  uint32_t skip;
} DrMeshFamily;
static _Thread_local DrMeshFamily *g_mesh_family;

static unsigned dr_mesh_sibling_count(const void *map, uintptr_t child)
{
  const uint8_t *stack[DR_MESH_OVERRIDES], *head, *node;
  unsigned depth = 0, visited = 0;
  uintptr_t count = dr_mesh_ptr(map, 16);
  if (!count || count > DR_MESH_OVERRIDES) return 0;
  head = (const uint8_t *)dr_mesh_ptr(map, 8);
  if (!head) return 0;
  node = (const uint8_t *)dr_mesh_ptr(head, 8);
  while (node != head || depth) {
    uintptr_t begin, end;
    while (node != head) {
      if (!node || depth+visited >= count) return 0;
      stack[depth++] = node;
      node = (const uint8_t *)dr_mesh_ptr(node, 0);
    }
    node = stack[--depth];
    ++visited;
    begin = dr_mesh_ptr(node, 0x30);
    end = dr_mesh_ptr(node, 0x38);
    if (begin && child >= begin && child < end && (end-begin)%DR_MESH_CHILD_BYTES == 0 &&
        (child-begin)%DR_MESH_CHILD_BYTES == 0 && end-begin <= DR_MESH_CHILD_BYTES*4096)
      return (unsigned)((end-child)/DR_MESH_CHILD_BYTES);
    node = (const uint8_t *)dr_mesh_ptr(node, 16);
  }
  return 0;
}

static int dr_mesh_plain_child(const uint8_t *d)
{
  return !d[0x11b] && !dr_mesh_ptr(d, 0xa0) && !dr_mesh_ptr(d, 0xb8) &&
         dr_mesh_ptr(d, 0x78) == dr_mesh_ptr(d, 0x80) && !d[0x114] &&
         dr_mesh_u32(d, 0xc0) == UINT32_MAX && dr_mesh_u32(d, 0xd0) == UINT32_MAX &&
         dr_mesh_u32(d, 0xe0) == UINT32_MAX && dr_mesh_u32(d, 0xf0) == UINT32_MAX;
}

/* All inputs to the native frame lookup, colour, lighting, filtering,
** mirror and bloom decisions must agree. Only local X and Y may vary. */
static uint32_t dr_mesh_siblings(const uint8_t *first)
{
  uint32_t n, limit;
  if (!g_mesh_family) return 0;
  limit = dr_mesh_sibling_count(g_mesh_family->map, (uintptr_t)first);
  if (limit < 2 || !dr_mesh_plain_child(first)) return 0;
  for (n = 1; n < limit && n < DR_MESH_OVERRIDES; ++n) {
    const uint8_t *d = first + DR_MESH_CHILD_BYTES*n;
    if (!dr_mesh_plain_child(d) || memcmp(d, first, 0x19) ||
        memcmp(d+0x108, first+0x108, 18) ||
        memcmp(g_mesh_api.colour((void *)(first+0x1c)),
               g_mesh_api.colour((void *)(d+0x1c)), 64)) break;
  }
  return n > 1 ? n : 0;
}

static void dr_mesh_child_key(DrMeshKey *key, const uint8_t *first, uint32_t n)
{
  uint32_t i;
  key->siblings = n;
  key->variant = dr_bucket_hash(key->variant ^ n);
  for (i = 0; i < n; ++i) {
    const uint8_t *xy = first+i*DR_MESH_CHILD_BYTES+0x100;
    memcpy(key->xy[i], xy, sizeof(key->xy[i]));
    key->variant = dr_bucket_hash(key->variant ^ dr_mesh_u32(xy, 0)) ^ dr_mesh_u32(xy, 4);
  }
}

/* Effects use the original hash even when the atlas comes from another
** Build. Resolve in native draw order, excluding invisible elements. */
static const DrMeshEffect *dr_mesh_effect_at(const DrMeshEffects *fx,
                                              const DrMeshKey *key, uint32_t i)
{
  const void *el = (const void *)(key->elements + 48*(key->count-1-i));
  uint32_t symbol = dr_mesh_u32(el, 16), j;
  for (j = 0; j < fx->count; ++j)
    if (fx->items[j].symbol == symbol) return &fx->items[j];
  return NULL;
}

static int dr_mesh_same_effect(const DrMeshEffect *a, const DrMeshEffect *b)
{
  return a == b || (a && b && a->colour == b->colour &&
                    !memcmp(a->params, b->params, sizeof(a->params)));
}

static void dr_mesh_submit(void *renderer, const DrMeshEntry *entry, const void *world,
                           const void *params, void *colour, const DrMeshEffect *effect,
                           void *shader, const DrMeshProgram *wide, uint32_t first, uint32_t n)
{
  float tinted[16];
  const float *matrix = g_mesh_api.colour(colour);
  if (effect) {
    params = effect->params;
    /* Same multiplication order as 0xdd2bf. Resolve the lazy symbol
    ** colour only for visible geometry, and pop it before any child. */
    if (effect->colour)
      matrix = dr_multiply(tinted, g_mesh_api.colour(effect->colour), matrix);
    ++g_mesh.effect_ranges;
  }
  g_mesh_api.push(renderer, 11, 3, params);
  g_mesh_api.push_matrix(renderer, 0, matrix);
  *(uint32_t *)((uint8_t *)renderer + 0x14) = entry->vbo;
  ++*g_mesh_api.draws;
  if (wide) {
    dr_mesh_draw_wide(renderer, world, n, shader, wide, first);
    ++g_mesh.wide[entry->pages - 3];
  } else {
    g_mesh_api.draw(renderer, world, first, n, 6);
    if (entry->pages == 2) ++g_mesh.dual;
  }
  *(uint32_t *)((uint8_t *)renderer + 0x14) = dr_mesh_u32((void *)entry->atlas[0], 0x80);
  g_mesh_api.pop(renderer, 0);
  g_mesh_api.pop(renderer, 11);
}

/* The world pass at 0xdea7f changes only stencil. 0xdd494 sets the
** reference to 2 + the number of preceding visible elements. */
static int dr_mesh_stencil_pass(void *r, const float *params, const void *children,
                                uint32_t drawn, uint32_t count)
{
  const uint8_t *state = r;
  return r && r == g_mesh.renderer && !g_stencil.first_error && !drawn &&
         dr_mesh_fade_frame(count) && params && params[0] == 1.f && params[2] == 0.f &&
         children && !dr_mesh_ptr(children, 16) && dr_mesh_u32(r, 0x938) == 2 &&
         dr_mesh_u32(r, 0x2c) == *g_mesh_api.shader && !state[0x11c] && state[0x11d] &&
         !state[0x13d] && dr_mesh_u32(r, 0x140) == 8 && !dr_mesh_u32(r, 0x16c) &&
         !dr_mesh_u32(r, 0x170) && dr_mesh_u32(r, 0x174) == 2 && dr_mesh_stock_world(r);
}

static int dr_mesh_composite_pass(void *r, const float *params, const void *children,
                                  uint32_t drawn, uint32_t count)
{
  const uint8_t *state = r;
  return r && r == g_mesh.renderer && !g_stencil.first_error && !drawn &&
         dr_mesh_fade_frame(count) &&
         params && params[0] == 0.f && params[2] == 0.f &&
         children && !dr_mesh_ptr(children, 16) && dr_mesh_u32(r, 0x938) == 2 &&
         dr_mesh_u32(r, 0x2c) == *g_mesh_api.shader && state[0x11c] && !state[0x11d] &&
         dr_mesh_u32(r, 0x120) == 3 && !state[0x13d] && dr_mesh_u32(r, 0x140) == 8 &&
         !dr_mesh_u32(r, 0x16c) && !dr_mesh_u32(r, 0x170) && !dr_mesh_u32(r, 0x174) &&
         dr_mesh_stock_world(r);
}

/* The game updates the multiplier and marks the 80-byte transform dirty.
** Let DR_MESH_RVA_COLOUR regenerate the same tint and HSV with full group opacity. */
static void dr_mesh_full_colour(uint8_t copy[80], const void *colour)
{
  memcpy(copy, colour, 80);
  copy[7] = 255;
  copy[14] = 1;
}

static int dr_mesh_composite(void *r, const DrMeshEntry *e, const void *params,
                             const void *colour, const void *world, void **bound,
                             uint32_t filter, uint32_t mip, uint32_t *drawn)
{
  uint8_t alpha = ((const uint8_t *)colour)[7];
  uint8_t copy[80];
  void *shader = NULL;
  const DrMeshProgram *wide = NULL;
  int ok;
  if (!alpha || alpha == 255 || !g_mesh_bind_vertices) return 0;
  if (e->pages > 2) {
    wide = dr_mesh_prepare(r, &shader);
    if (!wide) return 0;
  } else {
    shader = g_mesh_api.resource((void *)dr_mesh_ptr(r, 0x1b8), *g_mesh_api.shader);
    if (!shader) return 0;
  }
  if (!dr_mesh_bind_pages(e, r, bound, filter, mip)) return 0;
  dr_mesh_full_colour(copy, colour);
  g_mesh_set_stencil(r, 6, e->drawn+1, UINT32_MAX);
  g_mesh_api.push(r, 11, 3, params);
  g_mesh_api.push_matrix(r, 0, g_mesh_api.colour(copy));
  *(uint32_t *)((uint8_t *)r + 0x14) = e->vbo;
  dr_mesh_begin(r, world, shader);
  ok = dr_composite_draw(e, wide, alpha / 255.f);
  g_mesh_api.pop(r, 7);
  *(uint32_t *)((uint8_t *)r + 0x14) = dr_mesh_u32((void *)e->atlas[0], 0x80);
  g_mesh_api.pop(r, 0);
  g_mesh_api.pop(r, 11);
  *bound = NULL;
  if (!ok) { ++g_mesh.composite_fallback; return 0; }
  *drawn = e->drawn;
  *g_mesh_api.draws += 2;
  ++g_mesh.composite_passes;
  g_mesh.composite_saved += (int64_t)e->drawn - 2;
  return 1;
}

/* Retain the original vertex ranges and matrix multiplication order. Even
** tiny differences in interpolated UVs change coverage at alpha == 1.
** Repeated vertex end offsets identify hidden elements and missing ranges.
** Only visible elements consume a stencil reference. */
static int dr_mesh_stencil_plan(DrMeshEntry *e)
{
  const DrMeshKey *key = &e->key;
  static const float zero[2] = {0, 0};
  size_t bytes = e->drawn * sizeof(*e->stencil);
  DrStencilElement *plan;
  uint32_t i, visible = 0;
  if (!e->pages || e->pages > DR_MESH_PAGES || !dr_mesh_fade_frame(key->count) ||
      key->siblings || !e->drawn || e->drawn > key->count ||
      (e->drawn != key->count && !e->ends)) return 0;
  if (e->stencil) return 1;
  /* This exact anim.ksh lacks TRIPLE_ATLAS. Multiple Builds may use up
  ** to five units in total, but each stock draw can select only two. */
  for (i = 0; i < e->pages; i += e->span[i])
    if (!e->span[i] || e->span[i] > 2 || i + e->span[i] > e->pages) return 0;
  if (bytes > DR_STENCIL_PLAN_LIMIT - g_mesh.stencil_bytes || !(plan = malloc(bytes))) return 0;
  for (i = 0; i < key->count; ++i) {
    if (e->ends && e->ends[i] == (i ? e->ends[i-1] : 0)) continue;
    if (visible >= e->drawn) goto fail;
    const uint8_t *el = (const uint8_t *)key->elements + (key->count-1-i)*48;
    uint32_t symbol = dr_mesh_u32(el, 16), slot;
    uintptr_t build = dr_mesh_resolve(key, &symbol);
    const uint32_t *range;
    for (slot = 0; slot < e->pages && e->atlas[slot] != build; slot += e->span[slot]) {}
    if (!build || slot >= e->pages) goto fail;
    range = g_mesh_api.symbol((void *)build, &symbol, dr_mesh_u32(el, 32));
    if (!range || (range[5] && dr_mesh_u32((void *)build, 0x84) != UINT32_MAX)) goto fail;
    plan[visible].first = range[2];
    plan[visible].n = range[3];
    plan[visible].slot = slot;
    g_mesh_api.matrix(plan[visible].m, el, NULL, NULL, zero);
    ++visible;
  }
  if (visible != e->drawn) goto fail;
  e->stencil = plan;
  g_mesh.stencil_bytes += (uint32_t)bytes;
  if (g_mesh.stencil_bytes > g_mesh.peak_stencil_bytes)
    g_mesh.peak_stencil_bytes = g_mesh.stencil_bytes;
  return 1;
fail:
  free(plan);
  return 0;
}

static int dr_mesh_write_stencil(void *r, DrMeshEntry *e, const void *params,
                                 void *colour, const void *world, void **bound,
                                 uint32_t filter, uint32_t mip, uint32_t *drawn)
{
  void *shader = g_mesh_api.resource((void *)dr_mesh_ptr(r, 0x1b8), *g_mesh_api.shader);
  unsigned n;
  if (!shader || !g_mesh_bind_vertices || !dr_mesh_stencil_plan(e) ||
      !dr_mesh_bind_pages(e, r, bound, filter, mip)) return 0;
  /* Keep DST's state cache at the final reference. The private passes
  ** restore that same GL state before returning to the colour pass. */
  g_mesh_set_stencil(r, 7, e->drawn+1, UINT32_MAX);
  g_mesh_api.push(r, 11, 3, params);
  g_mesh_api.push_matrix(r, 0, g_mesh_api.colour(colour));
  *(uint32_t *)((uint8_t *)r + 0x14) = e->vbo;
  dr_mesh_begin(r, world, shader);
  n = dr_stencil_ids(e, g_mesh.checked_program, world);
  g_mesh_api.pop(r, 7);
  *(uint32_t *)((uint8_t *)r + 0x14) = dr_mesh_u32((void *)e->atlas[0], 0x80);
  g_mesh_api.pop(r, 0);
  g_mesh_api.pop(r, 11);
  *bound = NULL; /* Force stock traversal to load the first Build again. */
  if (!n) { ++g_mesh.stencil_fallback; return 0; }
  *drawn = e->drawn;
  *g_mesh_api.draws += n;
  ++g_mesh.stencil_passes;
  g_mesh.stencil_saved += (int64_t)e->drawn - n;
  return 1;
}

/* The first pass writes per-element stencil references, even at alpha zero.
** Only the last world pass (GL_GEQUAL, KEEP/KEEP/KEEP) may be a no-op.
** 0xdeb31 resets the drawn count for each pass. The caller consumes neither
** that count nor the last bound Build after the final iteration at 0xdec3b. */
static int dr_mesh_empty_colour_pass(void *r, const float *params, void *colour,
                                     const void *overrides, const void *children)
{
  static const float zero[16] = {0};
  DrMeshKey key;
  DrMeshEffects fx;
  const float *matrix;
  if (!r || r != g_mesh.renderer || !params || !colour || !overrides || !children ||
      ((const uint8_t *)colour)[7] || params[0] != 0.f || params[2] != 0.f ||
      dr_mesh_ptr(children, 16) || dr_mesh_u32(r, 0x938) != 2 ||
      dr_mesh_u32(r, 0x2c) != *g_mesh_api.shader ||
      dr_mesh_u32(r, 0x120) != 3 || ((const uint8_t *)r)[0x13d] ||
      dr_mesh_u32(r, 0x16c) || dr_mesh_u32(r, 0x170) || dr_mesh_u32(r, 0x174))
    return 0;
  if (!dr_mesh_overrides(&key, overrides, &fx, params, 0) || fx.count) return 0;
  matrix = g_mesh_api.colour(colour);
  return matrix && !memcmp(matrix, zero, sizeof(zero)) && dr_mesh_stock_world(r);
}

/* Return zero for native fallback, otherwise the number of child records
** consumed by this call (one for a parent or an independent child). */
static uint32_t dr_mesh_draw(void *renderer, const uint8_t *frame, const void *params,
                             const uint32_t *order, const uint8_t *layers,
                             const void *overrides, const void *children, void *build,
                             void **bound, const void *world, void *colour,
                             int unfiltered, uint32_t *drawn, const DrMeshArgs *args)
{
  DrMeshKey key;
  DrMeshEffects fx;
  DrMeshEntry *entry;
  uint8_t anchor[DR_MESH_ELEMENTS];
  int anchors;
  uint32_t siblings = 0;
  float child_world[16];
  const void *original_world = world;
  void *manager, *shader_obj = NULL;
  DrMeshProgram *wide = NULL;
  uint32_t filter = unfiltered ? 0 : 1, mip = unfiltered ? 0 : 2;
  uint32_t i;
  if (!frame || !renderer || !order || !layers || !overrides || !children ||
      !build || !bound || !world || !params || !colour || !drawn)
    return 0;
  /* 0x1706d0 accepts the same two non-skinned programs. Both decode
  ** POS2D_UV and use MatrixW with the same sampler mapping. Keep the
  ** active pass and its shader, only share object-space geometry. */
  {
    uint32_t shader = dr_mesh_u32(renderer, 0x2c);
    if (shader == UINT32_MAX ||
        (shader != *g_mesh_api.shader && shader != *g_mesh_api.bloom_shader))
      return 0;
  }
  key.count = dr_mesh_u32(frame, 0x20);
  if (!key.count || key.count > DR_MESH_ELEMENTS) return 0;
  if (args->pass == DR_MESH_COMPOSITE &&
      !dr_mesh_composite_pass(renderer, params, children, *drawn, key.count)) return 0;
  if (args->pass == DR_MESH_STENCIL &&
      !dr_mesh_stencil_pass(renderer, params, children, *drawn, key.count)) return 0;
  if (key.count == 1) {
    if (args->a26 || !g_mesh_siblings || !g_mesh_family) return 0;
    siblings = dr_mesh_siblings(layers-0x70);
    if (!siblings) return 0;
  }
  for (i = 0; i < 8; ++i)
    if (order[i] != UINT32_MAX) return 0;
  if ((!g_mesh_children && dr_mesh_ptr(children, 16)) ||
      !dr_mesh_pages(build) ||
      !dr_mesh_overrides(&key, overrides, &fx, params, (uint8_t)args->a18) ||
      !dr_mesh_layers(&key, layers)) return 0;
  if (args->pass != DR_MESH_NORMAL && fx.count) return 0;
  key.siblings = 0;
  if (siblings) {
    if (key.changes || key.hidden_count || fx.count) return 0;
    dr_mesh_child_key(&key, layers-0x70, siblings);
  }
  key.frame = (uintptr_t)frame;
  key.build = (uintptr_t)build;
  key.elements = dr_mesh_ptr(frame, 0x18);
  key.source = dr_mesh_u32(build, 0x80);
  key.generation = InterlockedCompareExchange(&g_mesh_generation, 0, 0);
  manager = (void *)dr_mesh_ptr(renderer, 0x1a8);
  /* Match the synchronous branch of CreateVertexBuffer.
  ** A queued upload is not usable by the draw immediately below. */
  if (!manager || !key.elements || key.source == UINT32_MAX || !g_mesh_api.can_upload() ||
      (g_mesh.renderer && (g_mesh.renderer != renderer || g_mesh.manager != manager)))
    return 0;
  anchors = dr_mesh_child_mask(&key, children, anchor);
  if (anchors < 0) return 0;
  if (!g_mesh.renderer) {
    g_mesh.sets = calloc(g_mesh_sets, sizeof(*g_mesh.sets));
    if (!g_mesh.sets) return 0;
    g_mesh.now = dr_qpc_now();
    g_mesh.tick = *g_mesh_api.tick;
  }
  g_mesh.renderer = renderer;
  g_mesh.manager = manager;
  entry = dr_mesh_get(&key);
  if (!entry || ((anchors || fx.count) && !entry->ends)) return 0;
  if (args->pass == DR_MESH_COMPOSITE)
    return dr_mesh_composite(renderer, entry, params, colour, world, bound, filter, mip, drawn);
  if (args->pass == DR_MESH_STENCIL)
    return dr_mesh_write_stencil(renderer, entry, params, colour, world, bound, filter, mip, drawn);
  if (entry->drawn < 2) return 0;
  if (!args->a26) {
    float offset[3];
    memcpy(offset, (const void *)args->a14, sizeof(offset));
    if (siblings) offset[0] = offset[1] = 0;
    dr_mesh_child_world(child_world, world, (const float *)args->a13, offset);
    world = child_world;
  }
  if (entry->pages > 2) {
    wide = dr_mesh_prepare(renderer, &shader_obj);
    if (!wide) { ++g_mesh.wide_fallback; return 0; }
  }
  /* A nested bake must not replace this entry while DST draws a child.
  ** Bind only at an actual range so a leading anchor sees the original
  ** Build and filter. DST also reuses the binding for consecutive draws
  ** of the same Build. */
  if (anchors || fx.count) {
    uint32_t start = 0, next = 0, visible = 0;
    int bound_range = 0;
    const DrMeshEffect *run = NULL;
    ++entry->pins;
    if (anchors) ++g_mesh.parents;
    if (fx.count) ++g_mesh.effect_frames;
    for (i = 0; i <= key.count; ++i) {
      uint32_t end = i ? entry->ends[i-1] : 0;
      const DrMeshEffect *state = NULL;
      int ordinary = i < key.count && !(anchors && anchor[i]);
      int failed;
      if (ordinary) {
        if (entry->ends[i] == end) continue;
        state = fx.count ? dr_mesh_effect_at(&fx, &key, i) : NULL;
        if (!visible) run = state;
        if (dr_mesh_same_effect(run, state)) {
          ++visible;
          continue;
        }
      }
      /* A parameter change alone keeps the page bindings. A recursive
      ** attachment draw may have replaced them, so bind again after it. */
      failed = visible && !bound_range && !dr_mesh_bind_pages(entry, renderer, bound, filter, mip);
      if (visible && !failed) {
        dr_mesh_submit(renderer, entry, world, params, colour, run, shader_obj, wide, start, end-start);
        *drawn += visible;
        g_mesh.saved += visible - 1;
        if (run) g_mesh.effect_elements += visible;
        if (anchors) ++g_mesh.segments;
        bound_range = 1;
      }
      if (!failed && ordinary) {
        run = state;
        visible = 1;
        start = end;
        continue;
      }
      if (failed || i < key.count) {
        /* Never replay a submitted prefix. The native loop walks backwards,
        ** so the unsubmitted suffix starts at the base of the element array. */
        uintptr_t el = failed ? key.elements : key.elements + (key.count-1-i)*48;
        uint32_t count = failed ? key.count-next : 1;
        uint64_t tmp[5];
        memcpy(tmp, frame, sizeof(tmp));
        memcpy((uint8_t *)tmp+24, &el, sizeof(el));
        memcpy((uint8_t *)tmp+32, &count, sizeof(count));
        if (failed) *bound = NULL;
        else ++g_mesh.anchors;
        DrMeshFamily family = {children, 0, 0}, *saved = g_mesh_family;
        g_mesh_family = &family;
        g_orig_draw_anim_frame(renderer, (const uint8_t *)tmp, (uintptr_t)params,
          (uintptr_t)order, (uintptr_t)layers, (uintptr_t)overrides, (uintptr_t)children,
          (uintptr_t)build, (uintptr_t)bound, (uintptr_t)original_world,
          args->a11, args->a12, args->a13, args->a14, args->a15, (uintptr_t)colour,
          unfiltered, args->a18, 0, 0, args->a21, 1, (uintptr_t)drawn, 0, args->a25, args->a26);
        g_mesh_family = saved;
        if (failed) break;
        next = i+1;
        start = entry->ends[i];
        visible = 0;
        bound_range = 0;
      }
    }
    --entry->pins;
  } else {
    if (!dr_mesh_bind_pages(entry, renderer, bound, filter, mip)) return 0;
    dr_mesh_submit(renderer, entry, world, params, colour, NULL, shader_obj, wide, 0, entry->vertices);
    *drawn += entry->drawn;
    g_mesh.saved += entry->drawn - 1;
  }
  if (!args->a26) ++g_mesh.children;
  if (siblings) {
    ++g_mesh.sibling_groups;
    g_mesh.siblings += siblings;
    /* Only commit a skip after a successful submission. dr_mesh_siblings
    ** bounded this run by both the current vector end and the group cap. */
    if (g_mesh_child_advance) {
      g_mesh.skipped_preparations += siblings-1;
      return siblings;
    }
    g_mesh_family->next = (uintptr_t)(layers-0x70) + DR_MESH_CHILD_BYTES;
    g_mesh_family->skip = siblings-1;
  }
  return 1;
}

#endif
