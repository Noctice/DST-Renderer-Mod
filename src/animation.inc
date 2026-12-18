/* The normal DrawAnimFrame callers ignore RAX. Only the verified child
   loop consumes it, as the extra byte distance past the current child. */
static uintptr_t dr_draw_anim_frame_hook(
  void *a1, const uint8_t *frame, uintptr_t a3, uintptr_t a4,
  uintptr_t a5,  uintptr_t a6,  uintptr_t a7,  uintptr_t a8,
  uintptr_t a9,  uintptr_t a10, uintptr_t a11, uintptr_t a12,
  uintptr_t a13, uintptr_t a14, uintptr_t a15, uintptr_t a16,
  uintptr_t a17, uintptr_t a18, uintptr_t a19, uintptr_t a20,
  uintptr_t a21, uintptr_t a22, uintptr_t a23, uintptr_t a24,
  uintptr_t a25, uintptr_t a26)
{
  /* Only the outer frame owns an AnimState. Recursive frames inherit
     the parent's float guard, and supply attachment transform + offset. */
  int scope = 0;
  DrMeshFamily family = {(const void *)a7, 0, 0}, *saved = g_mesh_family;
  if (!a26 && saved && saved->skip) {
    if (a5 == saved->next+0x70) {
      --saved->skip;
      saved->next += DR_MESH_CHILD_BYTES;
      return 0;
    }
    saved->skip = 0;
  }
  if (g_mesh_enabled && a26) dr_mesh_maintain(a1);
  if (g_mesh_enabled && g_mesh_skip_transparent && (uint32_t)a22 == 2 &&
      (uint32_t)a21 == 6 && a26 && !a13 && !a14 && !a24 &&
      !(uint8_t)a18 && !(uint8_t)a19 && !(uint8_t)a20 &&
      dr_mesh_empty_colour_pass(a1, (const float *)a3, (void *)a16,
                                (const void *)a6, (const void *)a7)) {
    ++g_mesh.skipped_colour_passes;
    return 0;
  }
  int pass = DR_MESH_NORMAL;
  if (g_mesh_enabled && g_mesh_set_stencil && (uint32_t)a22 == 2 && a26 && !(uint8_t)a18 &&
      frame && dr_mesh_fade_frame(dr_mesh_u32(frame, 0x20))) {
    if ((uint32_t)a21 == 7 && g_mesh_stencil) pass = DR_MESH_STENCIL;
    if ((uint32_t)a21 == 6 && g_mesh_composite) pass = DR_MESH_COMPOSITE;
  }
  if (g_mesh_enabled && !a24 && !(uint8_t)a19 && !(uint8_t)a20 &&
      ((uint32_t)a22 == 1 || pass != DR_MESH_NORMAL) && a5 && a1 &&
      ((a26 && !a13 && !a14 && !dr_mesh_u32((const void *)(a5-0xb8), 0)) ||
       (!a26 && g_mesh_children && g_mesh_depth && g_mesh_depth < 8 &&
        a13 && a14 && a15 && (uint32_t)a25 == UINT32_MAX))) {
    DrMeshArgs args = { a11, a12, a13, a14, a15, a18, a21, a25, a26, pass };
    if (pass == DR_MESH_NORMAL) { ++g_mesh_depth; scope = 1; }
    uint32_t consumed = dr_mesh_draw(a1, frame, (const void *)a3, (const uint32_t *)a4,
                                    (const uint8_t *)a5, (const void *)a6, (const void *)a7,
                                    (void *)a8, (void **)a9, (const void *)a10, (void *)a16,
                                    (uint8_t)a17, (uint32_t *)a23, &args);
    if (consumed) {
      if (scope) --g_mesh_depth;
      return (consumed-1)*DR_MESH_CHILD_BYTES;
    }
  }

  g_mesh_family = scope && a7 && g_mesh_children ? &family : NULL;
  g_orig_draw_anim_frame(a1, frame, a3, a4,
                         a5, a6, a7, a8, a9, a10, a11, a12,
                         a13, a14, a15, a16, a17, a18, a19, a20,
                         a21, a22, a23, a24, a25, a26);
  g_mesh_family = saved;
  if (scope) --g_mesh_depth;
  return 0;
}

/* Build 768513 has two identical reloads of the parent element (RSI).
   Use the second reload for both a successful draw and a missing frame.
   The original loop still adds one child and tests the vector end. Neither
   the vector nor any child object is edited. Only the recursive call uses
   this private return value, so call the hook directly at this site. */
static uint8_t g_child_step[] = {
    0x48,0xb8,0,0,0,0,0,0,0,0, /* mov rax, dr_draw_anim_frame_hook */
    0xff,0xd0,                   /* call rax */
    0x48,0x01,0xc3              /* add rbx, rax */
};


static int dr_install_child_advance(void)
{
  uintptr_t target = (uintptr_t)dr_draw_anim_frame_hook;
  memcpy(g_child_step + 2, &target, sizeof(target));
  return dr_change_code(DR_CHILD_LOOP_RVA, dr_child_loop, sizeof(dr_child_loop),
                        g_child_step, sizeof(g_child_step), "Child animation loop");
}
