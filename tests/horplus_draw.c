/* test_horplus.py inserts the renderer functions and lifted geometry hook. */
#include <assert.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
enum { MAX_VERTICES = 12 };
typedef struct {
    u32 vp_w, vp_h, vertex_count, vb_byte_offset;
    int rt_is_display, is_clear;
} D3D12DrawRecord;
typedef struct { int depth_test_enable; } rsx_state;
static float vertices[2][MAX_VERTICES][64];
static struct {
    void *vp_vb_mapped;
    int vp_parity;
    u32 width, height, out_w, out_h;
} s_d3d = { vertices, 1, 1280, 720, 5120, 1440 };
static int enabled;
static int tj_horplus_enabled(void) { return enabled; }

/* CLASSIFIER */

/* Exercise the generated hook with synthetic local store inputs. */
typedef union { u32 _u32[4]; float _f32[4]; } vec;
typedef struct { vec gpr[32], row; u32 viewport; } spu_context;
static vec spu_ai(vec v, int n) { v._u32[0] += n; return v; }
static vec spu_ls_read128(spu_context *ctx, u32 addr)
{
    assert(addr == 0x10e0);
    return ctx->row;
}
static u32 spu_ls_read32(spu_context *ctx, u32 addr)
{
    assert(addr == 0x10d4);
    return ctx->viewport;
}
#ifndef _WIN32
#define _WIN32 1
#endif
/* JOB */

static void check_cull(u32 viewport, float k)
{
    spu_context ctx = {0};
    ctx.viewport = viewport;
    ctx.gpr[3]._u32[0] = 0x1000;
    for (int i = 0; i < 4; ++i) ctx.row._f32[i] = (float)(1 << i);
    tj_geometryjob17spu_func_00004660(&ctx);
    for (int i = 0; i < 4; ++i) {
        assert(ctx.row._f32[i] == (float)(1 << i));
        assert(ctx.gpr[8]._f32[i] == ctx.row._f32[i] * k);
    }
    /* With W=1, an actor at X=1.125 must survive in both widened views. */
    assert((ctx.gpr[8]._f32[0] * 1.125f < 1.0f) == (k < 1.0f));
}

static void quad(float x, float y, float width, float height)
{
    const int corners[] = {0, 1, 2, 2, 1, 3};
    for (int i = 0; i < 6; ++i) {
        float *v = vertices[1][6+i];
        v[0] = x + ((corners[i] & 1) ? width : 0);
        v[1] = y + ((corners[i] & 2) ? height : 0);
        v[2] = 0.97f;
        v[3] = 1.0f;
    }
}

int main(void)
{
    const u32 scene = (1280u << 16) | 720u;
    check_cull(scene, 1); /* before device initialization */
    tj_horplus_configure();
    check_cull(scene, 1); /* disabled */
    enabled = 1;
    tj_horplus_configure();
    check_cull(scene, 0.5f);
    check_cull((1024u << 16) | 1024u, 1); /* shadow pass */
    check_cull((1280u << 16) | 1024u, 1);
    check_cull((1024u << 16) | 720u, 1);
    s_d3d.out_w = 3440;
    tj_horplus_configure();
    check_cull(scene, 2560.0f / 3440);
    s_d3d.out_w = 2560;
    tj_horplus_configure();
    check_cull(scene, 1);
    s_d3d.out_w = 1920;
    tj_horplus_configure();
    check_cull(scene, 1); /* narrower than 16:9 */

    D3D12DrawRecord draw = {1280, 720, 6, 6*256, 1, 0};
    rsx_state state = {0};
    /* Adjacent title clouds observed on the Asian build. */
    quad(-1.0026f, -0.9204f, 2, 1.9334f);
    assert(!tj_horplus_should_scale(&draw, &state));
    quad(0.9974f, -0.9204f, 2, 1.9334f);
    assert(!tj_horplus_should_scale(&draw, &state));
    quad(-1.0039f, 0.2741f, 2, 2.2815f);
    assert(!tj_horplus_should_scale(&draw, &state));
    quad(-1, -1, 2, 2);
    assert(!tj_horplus_should_scale(&draw, &state));
    vertices[1][9][2] = 0.6f;
    assert(tj_horplus_should_scale(&draw, &state));
    quad(-1, -1, 2, 2);
    vertices[1][11][3] = 2;
    assert(tj_horplus_should_scale(&draw, &state));
    quad(0.92f, 0, 0.18f, 0.2f); /* HUD crossing the right edge */
    assert(tj_horplus_should_scale(&draw, &state));
    state.depth_test_enable = 1;
    quad(-1, -1, 2, 0.3f);
    assert(!tj_horplus_should_scale(&draw, &state));
    quad(-1, -1, 2, 2);
    assert(tj_horplus_should_scale(&draw, &state));
    draw.rt_is_display = 0;
    assert(!tj_horplus_should_scale(&draw, &state));
    draw.rt_is_display = 1;
    draw.is_clear = 1;
    assert(!tj_horplus_should_scale(&draw, &state));
    draw.is_clear = 0;
    draw.vp_h = 1024;
    assert(!tj_horplus_should_scale(&draw, &state));
    return 0;
}
