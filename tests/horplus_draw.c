/* test_horplus.py inserts the classifier from tj-horplus.patch below. */
#include <assert.h>
#include <stdint.h>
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
static struct { void *vp_vb_mapped; int vp_parity; } s_d3d = { vertices, 1 };

/* CLASSIFIER */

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
