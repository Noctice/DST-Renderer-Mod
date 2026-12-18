#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static inline float sj_fabsf(float x)
{
  return (x < 0.0f) ? -x : x;
}

static inline int sj_isfinitef(float x)
{
  uint32_t bits;
  memcpy(&bits, &x, sizeof(bits));
  return (bits & 0x7f800000U) != 0x7f800000U;
}

/* --- Opt 7: Bloom NDC AABB Projection & Overlap State -------------------- */

#define SJ_BLOOM_MAX_RECTS 64

typedef struct SjBloomRect {
  float minx;
  float miny;
  float maxx;
  float maxy;
} SjBloomRect;

typedef struct SjBloomState {
  SjBloomRect rects[SJ_BLOOM_MAX_RECTS];
  int         count;
  int         fullscreen;
  int         pv_valid;
  int32_t     last_view_id;
  float       pv[16];
} SjBloomState;

static inline void sj_bloom_reset(SjBloomState *st)
{
  st->count = 0;
  st->fullscreen = 0;
  st->pv_valid = 0;
  st->last_view_id = -1;
}

/* Conservative rotation-invariant upper bound on world matrix scale (>= 1.0).
   World matrix is row-major with translation in [3, 7, 11] (column-vector
   convention p_world = M * [x, y, z, 1]^T), so the tight L_inf half-extent
   bound is the maximum ROW L1 norm over [0,1,2], [4,5,6], [8,9,10] (A-17). */
static inline float sj_bloom_mat4_max_scale(const float m[16])
{
  float r0 = sj_fabsf(m[0]) + sj_fabsf(m[1]) + sj_fabsf(m[2]);
  float r1 = sj_fabsf(m[4]) + sj_fabsf(m[5]) + sj_fabsf(m[6]);
  float r2 = sj_fabsf(m[8]) + sj_fabsf(m[9]) + sj_fabsf(m[10]);
  float s = r0 > r1 ? r0 : r1;
  if (r2 > s) s = r2;
  if (!(s > 1.0f) || !sj_isfinitef(s)) s = 1.0f;
  return s;
}

/* Project an axis-aligned world box [x0..x1] x [y0..y1] x [z0..z1] through
   row-major PV (column-vector convention: clip = PV * [x, y, z, 1]^T).
   Returns 1 on success, 0 if any corner is behind camera (w <= 0.1) or non-finite. */
static inline int sj_bloom_project_aabb(const float pv[16],
                                        float x0, float y0, float z0,
                                        float x1, float y1, float z1,
                                        SjBloomRect *out_rect)
{
  const float xs[2] = { x0, x1 };
  const float ys[2] = { y0, y1 };
  const float zs[2] = { z0, z1 };
  float minx = 0.0f, miny = 0.0f, maxx = 0.0f, maxy = 0.0f;
  int first = 1;
  int ix, iy, iz;

  for (ix = 0; ix < 2; ix++) {
    float x = xs[ix];
    float px0 = pv[0] * x + pv[3];
    float py0 = pv[4] * x + pv[7];
    float pw0 = pv[12] * x + pv[15];
    for (iy = 0; iy < 2; iy++) {
      float y = ys[iy];
      float pxy0 = px0 + pv[1] * y;
      float pyy0 = py0 + pv[5] * y;
      float pwy0 = pw0 + pv[13] * y;
      for (iz = 0; iz < 2; iz++) {
        float z = zs[iz];
        float cw = pwy0 + pv[14] * z;
        float inv_w, nx, ny;
        if (!(cw > 0.1f) || !sj_isfinitef(cw))
          return 0;
        inv_w = 1.0f / cw;
        nx = (pxy0 + pv[2] * z) * inv_w;
        ny = (pyy0 + pv[6] * z) * inv_w;
        if (!sj_isfinitef(nx) || !sj_isfinitef(ny))
          return 0;
        if (first) {
          minx = maxx = nx;
          miny = maxy = ny;
          first = 0;
        } else {
          if (nx < minx) minx = nx;
          if (nx > maxx) maxx = nx;
          if (ny < miny) miny = ny;
          if (ny > maxy) maxy = ny;
        }
      }
    }
  }
  out_rect->minx = minx;
  out_rect->miny = miny;
  out_rect->maxx = maxx;
  out_rect->maxy = maxy;
  return 1;
}

static inline void sj_bloom_add_world_aabb(SjBloomState *st, const float pv[16],
                                           float x0, float y0, float z0,
                                           float x1, float y1, float z1)
{
  SjBloomRect r;
  if (st->fullscreen)
    return;
  if (st->count >= SJ_BLOOM_MAX_RECTS) {
    st->fullscreen = 1;
    return;
  }
  if (!sj_bloom_project_aabb(pv, x0, y0, z0, x1, y1, z1, &r)) {
    st->fullscreen = 1;
    return;
  }
  st->rects[st->count++] = r;
}

static inline int sj_bloom_rects_overlap(const SjBloomRect *a, const SjBloomRect *b)
{
  return !(a->maxx < b->minx || a->minx > b->maxx ||
           a->maxy < b->miny || a->miny > b->maxy);
}

static inline int sj_bloom_overlaps_any(const SjBloomState *st, const SjBloomRect *r)
{
  int i;
  for (i = 0; i < st->count; i++) {
    if (sj_bloom_rects_overlap(r, &st->rects[i]))
      return 1;
  }
  return 0;
}

/* --- Opt 8: Uniform Value Cache, Hash-Slot Cache & fastanim_bones Trim --- */

#define SJ_UC_VAL_SETS   2048U
#define SJ_UC_VAL_MASK   (SJ_UC_VAL_SETS - 1U)
#define SJ_UC_SLOT_CAP   512U
#define SJ_UC_SLOT_MASK  (SJ_UC_SLOT_CAP - 1U)
#define SJ_FASTANIM_BONES_HASH 0x16b27f9dU

typedef struct SjUniformValEntry {
  const void *shader;
  const void *defs_base;
  uint32_t    gl_prog;
  int32_t     gl_loc;
  uint16_t    type;
  uint16_t    byte_size;
  uint8_t     valid;
  uint8_t     pad[3];
  uint8_t     bytes[64];
} SjUniformValEntry;

typedef struct SjUniformValSet {
  SjUniformValEntry way[2];
  uint8_t           next_evict;
} SjUniformValSet;

typedef struct SjUniformValCache {
  SjUniformValSet sets[SJ_UC_VAL_SETS];
} SjUniformValCache;

typedef struct SjUniformSlotEntry {
  uint32_t hash;
  uint32_t slot_idx;
  uint32_t gen;
} SjUniformSlotEntry;

typedef struct SjUniformSlotCache {
  const void        *last_utable;
  uint32_t           last_num_slots;
  uint32_t           gen;
  SjUniformSlotEntry entries[SJ_UC_SLOT_CAP];
} SjUniformSlotCache;

static inline uint32_t sj_uc_mix32(uint32_t x)
{
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

static inline void sj_uc_slot_validate_table(SjUniformSlotCache *sc,
                                             const void *utable,
                                             uint32_t num_slots)
{
  if (sc->last_utable != utable || num_slots < sc->last_num_slots || sc->gen == 0) {
    sc->gen++;
    if (sc->gen == 0) {
      memset(sc->entries, 0, sizeof(sc->entries));
      sc->gen = 1;
    }
    sc->last_utable = utable;
  }
  sc->last_num_slots = num_slots;
}

static inline int sj_uc_slot_lookup(const SjUniformSlotCache *sc,
                                    uint32_t hash, uint32_t num_slots,
                                    uint32_t *out_slot_idx)
{
  uint32_t base = sj_uc_mix32(hash) & SJ_UC_SLOT_MASK;
  uint32_t gen = sc->gen;
  uint32_t p;

  for (p = 0; p < 4; p++) {
    const SjUniformSlotEntry *e = &sc->entries[(base + p) & SJ_UC_SLOT_MASK];
    if (e->gen == gen && e->hash == hash) {
      if (e->slot_idx < num_slots) {
        *out_slot_idx = e->slot_idx;
        return 1;
      }
      return 0;
    }
  }
  return 0;
}

static inline void sj_uc_slot_insert(SjUniformSlotCache *sc,
                                     uint32_t hash, uint32_t slot_idx)
{
  uint32_t base = sj_uc_mix32(hash) & SJ_UC_SLOT_MASK;
  uint32_t gen = sc->gen;
  uint32_t p;
  SjUniformSlotEntry *target = &sc->entries[base];

  for (p = 0; p < 4; p++) {
    SjUniformSlotEntry *e = &sc->entries[(base + p) & SJ_UC_SLOT_MASK];
    if (e->gen != gen || e->hash == hash) {
      target = e;
      break;
    }
  }
  target->hash = hash;
  target->slot_idx = slot_idx;
  target->gen = gen;
}

/* Returns 1 if the cached uniform value matches (skip GL upload),
   or 0 if GL upload is required (updating the cache entry). */
static inline int sj_uc_val_check_and_update(SjUniformValCache *vc,
                                             const void *shader,
                                             const void *defs_base,
                                             uint32_t gl_prog, int32_t gl_loc,
                                             uint16_t type,
                                             const void *data, size_t byte_size,
                                             int force_upload)
{
  uint32_t h;
  SjUniformValSet *set;
  SjUniformValEntry *e;
  int w;

  if (gl_prog == 0 || gl_loc < 0 || byte_size == 0 || byte_size > 64)
    return 0;

  h = (gl_prog * 2654435761U) ^ ((uint32_t)gl_loc * 2246822519U);
  h ^= h >> 16;
  set = &vc->sets[h & SJ_UC_VAL_MASK];

  for (w = 0; w < 2; w++) {
    e = &set->way[w];
    if (e->valid && e->gl_prog == gl_prog && e->gl_loc == gl_loc) {
      if (!force_upload &&
          e->shader == shader &&
          e->defs_base == defs_base &&
          e->type == type &&
          e->byte_size == (uint16_t)byte_size &&
          memcmp(e->bytes, data, byte_size) == 0) {
        return 1;
      }
      e->shader = shader;
      e->defs_base = defs_base;
      e->type = type;
      e->byte_size = (uint16_t)byte_size;
      memcpy(e->bytes, data, byte_size);
      return 0;
    }
  }

  if (!set->way[0].valid) {
    w = 0;
  } else if (!set->way[1].valid) {
    w = 1;
  } else {
    w = (int)(set->next_evict & 1U);
    set->next_evict ^= 1U;
  }
  e = &set->way[w];
  e->shader = shader;
  e->defs_base = defs_base;
  e->gl_prog = gl_prog;
  e->gl_loc = gl_loc;
  e->type = type;
  e->byte_size = (uint16_t)byte_size;
  e->valid = 1;
  memcpy(e->bytes, data, byte_size);
  return 0;
}

static inline int sj_fastanim_bone_vec4_count_from_n(uint32_t n)
{
  if (n == 0)
    return 2;
  if (n >= 32U)
    return 64;
  return (int)(n * 2U);
}

static inline int32_t sj_fastanim_trim_count(int32_t orig_count, int active_vec4s)
{
  if (active_vec4s > 0 && active_vec4s < orig_count)
    return (int32_t)active_vec4s;
  return orig_count;
}
