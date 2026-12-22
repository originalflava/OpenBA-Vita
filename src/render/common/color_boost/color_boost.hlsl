// ============================================================================
// src/render/common/color_boost/color_boost.hlsl -- ext.color_boost: stronger colours in the town's picture
// ============================================================================
// NOT RETAIL. Our own shader. It replaces the plain copy where ext.scene_scale stretches the 3D view over the frame
// (src/render/vulkan/present.cpp), so it costs no pass of its own and the windows, drawn after it, keep their
// colours. Compiled offline by tools/water_shaders.py (fxc, ps_4_0) once per strength, with and without SHARPEN.
//
// A colour that is strong already gets less of the push, so grass and water gain and a red roof does not glow. The
// contrast turns around a tone a little under the middle: the town keeps its brightness.
// ============================================================================

#ifndef SATURATION
#define SATURATION 0.22
#define CONTRAST 1.05
#endif

Texture2D g_town : register(t0);
SamplerState g_linear : register(s0);

static const float kTurn = 0.42;

float4 PSColorBoost(float2 uv : TEXCOORD0) : SV_Target {
#ifdef SHARPEN
    // ext.scene_scale_sharpen: steeper edges. Each colour moves away from the mean of its four neighbours, one
    // pixel of the frame away, and stays between the darkest and the brightest of the five: no bright rims.
    const float2 dx = float2(ddx(uv.x), 0.0);
    const float2 dy = float2(0.0, ddy(uv.y));
    const float3 middle = g_town.Sample(g_linear, uv).rgb;
    const float3 left = g_town.Sample(g_linear, uv - dx).rgb;
    const float3 right = g_town.Sample(g_linear, uv + dx).rgb;
    const float3 up = g_town.Sample(g_linear, uv - dy).rgb;
    const float3 down = g_town.Sample(g_linear, uv + dy).rgb;
    const float3 darkest = min(middle, min(min(left, right), min(up, down)));
    const float3 brightest = max(middle, max(max(left, right), max(up, down)));
    const float3 away = middle - 0.25 * (left + right + up + down);
    const float3 town = clamp(middle + away * SHARPEN, darkest, brightest);
#else
    const float3 town = g_town.Sample(g_linear, uv).rgb;
#endif
    const float grey = dot(town, float3(0.299, 0.587, 0.114));
    const float strong = max(town.r, max(town.g, town.b)) - min(town.r, min(town.g, town.b));
    const float3 vivid = town + (town - grey) * (SATURATION * (1.5 - strong));
    return float4((vivid - kTurn) * CONTRAST + kTurn, 1.0);
}
