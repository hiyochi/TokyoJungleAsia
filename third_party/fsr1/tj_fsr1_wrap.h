/* Tokyo Jungle RSX D3D12 FSR 1 shader glue.
 * Concatenated in order: tj_fsr1_pre_hlsl + ffx_a.h + ffx_fsr1.h + tj_fsr1_post_hlsl.
 * Compiled with D3DCompile (vs_5_0 / ps_5_0) through tj_shader_compile_cached.
 * Shared with tests/test_fsr1_shader.py so tests compile the exact game shaders. */
#ifndef TJ_FSR1_WRAP_H
#define TJ_FSR1_WRAP_H

static const char tj_fsr1_pre_hlsl[] =
    "#define A_GPU 1\n"
    "#define A_HLSL 1\n"
    /* Full 32-bit float path (FsrEasuF / FsrRcasF), no min16float required. */
    "#define FSR_EASU_F 1\n"
    "#define FSR_RCAS_F 1\n"
    "#define FSR_RCAS_DENOISE 1\n"
    "#line 1 \"ffx_a.h\"\n";

static const char tj_fsr1_mid_hlsl[] =
    "\n#line 1 \"ffx_fsr1.h\"\n";

static const char tj_fsr1_post_hlsl[] =
    "\n#line 1 \"tj_fsr1_glue\"\n"
    "Texture2D<float4> tj_tex : register(t0);\n"
    "SamplerState tj_smp : register(s0);\n"
    "cbuffer TjFsrC : register(b0) { uint4 c0; uint4 c1; uint4 c2; uint4 c3; };\n"
    /* Gather4 returns (bottom-left, bottom-right, top-right, top-left), which is
     * the exact bczz / ijfe / klhg layout FsrEasuF unpacks below. */
    "AF4 FsrEasuRF(AF2 p) { return tj_tex.GatherRed(tj_smp, p); }\n"
    "AF4 FsrEasuGF(AF2 p) { return tj_tex.GatherGreen(tj_smp, p); }\n"
    "AF4 FsrEasuBF(AF2 p) { return tj_tex.GatherBlue(tj_smp, p); }\n"
    "AF4 FsrRcasLoadF(ASU2 p) { uint w, h; tj_tex.GetDimensions(w, h);\n"
    "  int2 q = clamp((int2)p, int2(0, 0), int2((int)w - 1, (int)h - 1));\n"
    "  return tj_tex.Load(int3(q, 0)); }\n"
    "void FsrRcasInputF(inout AF1 r, inout AF1 g, inout AF1 b) {}\n"
    "struct TjFsrV { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };\n"
    "TjFsrV fsr_vs(uint id : SV_VertexID) { TjFsrV v;\n"
    "  v.uv = float2((id << 1) & 2, id & 2);\n"
    "  v.pos = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1); return v; }\n"
    /* c3.zw (EASU to backbuffer) / c1.xy (RCAS to backbuffer) hold the inner
     * viewport origin in backbuffer pixels (0,0 for full-frame or mid target). */
    "float4 easu_ps(TjFsrV i) : SV_TARGET { AF3 pix;\n"
    "  float2 ip = i.pos.xy - float2(c3.z, c3.w);\n"
    "  FsrEasuF(pix, (AU2)ip, c0, c1, c2, c3);\n"
    "  return float4(saturate(pix), 1.0); }\n"
    "float4 rcas_ps(TjFsrV i) : SV_TARGET { float r, g, b;\n"
    "  float2 ip = i.pos.xy - float2(c1.x, c1.y);\n"
    "  FsrRcasF(r, g, b, (AU2)ip, c0);\n"
    "  return float4(saturate(r), saturate(g), saturate(b), 1.0); }\n"
    /* Catmull-Rom bicubic resample (4 bilinear taps) used for Smoothing=Off (or
     * filter fallback) when back buffer size differs from display surface. */
    "float4 tj_cubic_w(float f) { float f2 = f * f, f3 = f2 * f;\n"
    "  return float4(0.5 * (2.0 * f2 - f - f3), 1.5 * f3 - 2.5 * f2 + 1.0,\n"
    "               -1.5 * f3 + 2.0 * f2 + 0.5 * f, 0.5 * f3 - 0.5 * f2); }\n"
    "float4 blit_ps(TjFsrV i) : SV_TARGET {\n"
    "  uint tw, th; tj_tex.GetDimensions(tw, th); float2 sz = float2(tw, th);\n"
    "  float2 p = i.uv * sz - 0.5, ip = floor(p), f = p - ip;\n"
    "  float4 wx = tj_cubic_w(f.x), wy = tj_cubic_w(f.y);\n"
    "  float wxa = wx.x + wx.y, wxb = wx.z + wx.w, wya = wy.x + wy.y, wyb = wy.z + wy.w;\n"
    "  float ax = (ip.x - 0.5) + wx.y / (abs(wxa) > 1e-6 ? wxa : 1e-6);\n"
    "  float bx = (ip.x + 1.5) + wx.w / (abs(wxb) > 1e-6 ? wxb : 1e-6);\n"
    "  float ay = (ip.y - 0.5) + wy.y / (abs(wya) > 1e-6 ? wya : 1e-6);\n"
    "  float by = (ip.y + 1.5) + wy.w / (abs(wyb) > 1e-6 ? wyb : 1e-6);\n"
    "  float3 c00 = tj_tex.SampleLevel(tj_smp, float2(ax, ay) / sz, 0).rgb;\n"
    "  float3 c10 = tj_tex.SampleLevel(tj_smp, float2(bx, ay) / sz, 0).rgb;\n"
    "  float3 c01 = tj_tex.SampleLevel(tj_smp, float2(ax, by) / sz, 0).rgb;\n"
    "  float3 c11 = tj_tex.SampleLevel(tj_smp, float2(bx, by) / sz, 0).rgb;\n"
    "  float3 col = c00 * (wxa * wya) + c10 * (wxb * wya) + c01 * (wxa * wyb) + c11 * (wxb * wyb);\n"
    "  return float4(saturate(col), 1.0); }\n"
    /* Lightweight standalone post-FX pass (color grade / vibrance / de-haze / gamma).
     * Reuses TjFsrC: c0 = asfloat(contrast, saturation, gamma, vibrance),
     * c1 = asfloat(lift_de_haze, gain, 0, 0). Neutral defaults skip this pass. */
    "float4 postfx_ps(TjFsrV i) : SV_TARGET {\n"
    "  uint tw, th; tj_tex.GetDimensions(tw, th);\n"
    "  float2 uv = (i.pos.xy) / float2(max(tw, 1u), max(th, 1u));\n"
    "  float3 col = tj_tex.SampleLevel(tj_smp, i.uv, 0).rgb;\n"
    "  float contrast = asfloat(c0.x);\n"
    "  float sat      = asfloat(c0.y);\n"
    "  float gamma_v  = asfloat(c0.z);\n"
    "  float vibrance = asfloat(c0.w);\n"
    "  float lift     = asfloat(c1.x);\n"
    "  float gain     = asfloat(c1.y);\n"
    "  col = max(col - lift, 0.0) * gain;\n"
    "  col = (col - 0.5) * contrast + 0.5;\n"
    "  float luma = dot(saturate(col), float3(0.2126, 0.7152, 0.0722));\n"
    "  float max_c = max(col.r, max(col.g, col.b));\n"
    "  float min_c = min(col.r, min(col.g, col.b));\n"
    "  float cur_s = max_c - min_c;\n"
    "  float vib_w = vibrance * (1.0 - saturate(cur_s * 1.5));\n"
    "  col = lerp(luma.xxx, col, max(sat + vib_w, 0.0));\n"
    "  col = pow(saturate(col), max(gamma_v, 0.1));\n"
    "  return float4(saturate(col), 1.0); }\n";

#endif /* TJ_FSR1_WRAP_H */
