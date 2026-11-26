#ifndef UI_RENDER_D3D11_SHADERS_H_
#define UI_RENDER_D3D11_SHADERS_H_

#pragma once

namespace ui
{
namespace d3d11
{

/**
 * HLSL sources for the D3D11 backend.
 *
 * Conventions:
 *  - All geometry is submitted in logical pixels, the vertex shader subtracts
 *    the window origin and converts to clip space.
 *  - Pixel shaders work on premultiplied alpha because every duilib surface is
 *    composited with premultiplied blending (including layered windows).
 *  - Clips are evaluated analytically in the pixel shader. Rectangular and
 *    rounded rectangular clips can be intersected without a stencil pass.
 */
inline const char* kShaderSource = R"HLSL(
cbuffer Frame : register(b0)
{
    float2 g_origin;        // -window origin, in pixels
    float2 g_targetSize;    // render target size, in pixels
    uint   g_clipCount;
    uint3  g_clipPad;
    float4 g_clipCenter[8]; // xy = center, zw = half extents (logical pixels)
    float4 g_clipRadius[8]; // xy = corner radius, z = rounded flag
};

cbuffer Draw : register(b1)
{
    float4 g_color;         // straight (non premultiplied) color
    float4 g_params;        // x = opacity
};

cbuffer PassData : register(b2)
{
    float4 g_passA;
    float4 g_passB;
    float4 g_passC;
    float4 g_passD;
};

Texture2D    g_texture : register(t0);
SamplerState g_sampler : register(s0);

struct VSInput
{
    float2 position : POSITION;
    float2 uv       : TEXCOORD0;
};

struct VSOutput
{
    float4 position : SV_Position;
    float2 uv       : TEXCOORD0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    float2 devicePosition = input.position + g_origin;
    output.position = float4(
        devicePosition.x / g_targetSize.x * 2.0 - 1.0,
        1.0 - devicePosition.y / g_targetSize.y * 2.0,
        0.0, 1.0);
    output.uv = input.uv;
    return output;
}

float RoundedRectDistance(float2 pixelPos, float2 center, float2 halfSize, float2 radius)
{
    float2 r = max(radius, float2(1e-4, 1e-4));
    r = min(r, max(halfSize, float2(0.0, 0.0)));
    float2 q = (abs(pixelPos - center) - halfSize + r) / r;
    return (length(max(q, float2(0.0, 0.0))) + min(max(q.x, q.y), 0.0) - 1.0) * min(r.x, r.y);
}

float ClipCoverage(float2 pixelPos)
{
    float coverage = 1.0;
    // Unrolled with constant indices: some drivers mishandle dynamic indexing of
    // a second cbuffer array in a loop, and this form is also cheaper.
    [unroll]
    for (int i = 0; i < 8; ++i)
    {
        if (i >= (int)g_clipCount)
            break;
        float4 centerHalf = g_clipCenter[i];
        float4 radiusInfo = g_clipRadius[i];
        float2 q = abs(pixelPos - centerHalf.xy) - centerHalf.zw;
        float distance = 0.0;
        if (radiusInfo.z > 0.5)
            distance = RoundedRectDistance(pixelPos, centerHalf.xy, centerHalf.zw, radiusInfo.xy);
        else
            distance = max(q.x, q.y);
        coverage *= saturate(0.5 - distance);
    }
    return coverage;
}

float4 PSSolid(VSOutput input, float4 screenPosition : SV_Position) : SV_Target
{
    float coverage = ClipCoverage(screenPosition.xy);
    float4 color = g_color;
    color.rgb *= color.a;
    color *= g_params.x;
    return color * coverage;
}

float4 PSTexture(VSOutput input, float4 screenPosition : SV_Position) : SV_Target
{
    // Source textures are BGRA with premultiplied alpha (GDI+ HBITMAP layout).
    float4 color = g_texture.Sample(g_sampler, input.uv);
    color *= g_params.x;
    color *= ClipCoverage(screenPosition.xy);
    return color;
}

float4 PSGlyph(VSOutput input, float4 screenPosition : SV_Position) : SV_Target
{
    float alpha = g_texture.Sample(g_sampler, input.uv).r * g_color.a * g_params.x;
    float3 rgb = g_color.rgb * alpha;
    return float4(rgb, alpha) * ClipCoverage(screenPosition.xy);
}

float4 PSCopy(VSOutput input, float4 screenPosition : SV_Position) : SV_Target
{
    float4 color = g_texture.Sample(g_sampler, input.uv);
    color *= g_params.x;
    color *= ClipCoverage(screenPosition.xy);
    return color;
}

float4 PSShadowRing(float4 screenPosition : SV_Position) : SV_Target
{
    float2 outerMin = g_passA.xy;
    float2 outerMax = g_passA.zw;
    float2 outerCenter = (outerMin + outerMax) * 0.5;
    float2 outerHalf = max((outerMax - outerMin) * 0.5, float2(0.0, 0.0));
    float2 radius = min(max(g_passC.xy, float2(0.0, 0.0)), outerHalf);

    float2 p = screenPosition.xy;
    float outerDistance = RoundedRectDistance(p, outerCenter, outerHalf, radius);
    float outerCoverage = saturate(0.5 - outerDistance);

    float innerCoverage = 0.0;
    if (g_passB.z > g_passB.x && g_passB.w > g_passB.y)
    {
        float2 innerMin = g_passB.xy;
        float2 innerMax = g_passB.zw;
        float2 innerCenter = (innerMin + innerMax) * 0.5;
        float2 innerHalf = max((innerMax - innerMin) * 0.5, float2(0.0, 0.0));
        float2 innerRadius = min(radius, innerHalf);
        float innerDistance = RoundedRectDistance(p, innerCenter, innerHalf, innerRadius);
        innerCoverage = saturate(0.5 - innerDistance);
    }

    float coverage = outerCoverage * (1.0 - innerCoverage);
    // Approximate the GDI+ path gradient: transparent in the center, full color
    // at 70% of the way to the outer edge. This also makes bExclude=false a soft
    // shadow instead of a solid filled rectangle.
    float2 halfLength = max(outerHalf, float2(1.0, 1.0));
    float radial = length((p - outerCenter) / halfLength);
    coverage *= saturate(radial / 0.7);
    float4 color = g_passD;
    color.rgb *= color.a;
    return color * coverage;
}

float4 PSBlurHorizontal(float4 screenPosition : SV_Position) : SV_Target
{
    float radius = g_passA.x;
    float2 texel = g_passA.yz;
    float2 uv = screenPosition.xy * texel;
    if (radius <= 0.01)
        return g_texture.Sample(g_sampler, uv);

    float sigma = max(radius * 0.5, 0.5);
    int kernelRadius = min((int)ceil(sigma * 3.0), 16);
    float4 sum = 0.0;
    float weightSum = 0.0;
    [loop]
    for (int i = -16; i <= 16; ++i)
    {
        if (abs(i) > kernelRadius)
            continue;
        float weight = exp(-(float(i) * float(i)) / (2.0 * sigma * sigma));
        sum += g_texture.Sample(g_sampler, uv + float2(i * texel.x, 0.0)) * weight;
        weightSum += weight;
    }
    return sum / max(weightSum, 1e-5);
}

float4 PSBlurVertical(float4 screenPosition : SV_Position) : SV_Target
{
    float radius = g_passA.x;
    float2 texel = g_passA.yz;
    float2 uv = screenPosition.xy * texel;
    if (radius <= 0.01)
        return g_texture.Sample(g_sampler, uv);

    float sigma = max(radius * 0.5, 0.5);
    int kernelRadius = min((int)ceil(sigma * 3.0), 16);
    float4 sum = 0.0;
    float weightSum = 0.0;
    [loop]
    for (int i = -16; i <= 16; ++i)
    {
        if (abs(i) > kernelRadius)
            continue;
        float weight = exp(-(float(i) * float(i)) / (2.0 * sigma * sigma));
        sum += g_texture.Sample(g_sampler, uv + float2(0.0, i * texel.y)) * weight;
        weightSum += weight;
    }
    return sum / max(weightSum, 1e-5);
}
)HLSL";

} // namespace d3d11
} // namespace ui

#endif // UI_RENDER_D3D11_SHADERS_H_
