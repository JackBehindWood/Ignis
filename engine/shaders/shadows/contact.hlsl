// A march from each pixel toward the sun through the depth buffer, for the shadows of things too small or too close
// for the maps.
#include "ScreenNoise.hlsl"

struct ContactParams
{
    float4x4 view_projection; // of the camera at the origin, jittered as the depth is
    float4x4 inverse_view_projection;
    float4   camera_forward; // w: 1 when orthographic
    float4   sun;            // toward it; w: how far the march goes
    uint2    size;
    uint     steps;
    uint     frame;
    float2   depth_terms; // of the projection: z scale and offset
    uint2    half_size;   // of the image written
    uint2    offset;      // of the full pixel each texel of it traces
};

ConstantBuffer<ContactParams> g_params : register(b0, space8);
Texture2D<float>    g_depth : register(t0, space9);
RWTexture2D<float2> g_contact : register(u1, space9); // how much sun gets through, view depth

// Relative to the camera, along the world's axes.
float3 position_of(float2 pixel, float depth)
{
    float2 ndc    = pixel / float2(g_params.size) * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float4 offset = mul(g_params.inverse_view_projection, float4(ndc, depth, 1.0));
    return offset.xyz / offset.w;
}

float view_depth_of(float depth)
{
    return g_params.camera_forward.w != 0.0 ? (depth - g_params.depth_terms.y) / g_params.depth_terms.x
                                            : g_params.depth_terms.y / (depth - g_params.depth_terms.x);
}

float3 position_at(int2 pixel)
{
    pixel = clamp(pixel, int2(0, 0), int2(g_params.size) - 1);
    return position_of(float2(pixel) + 0.5, g_depth.Load(int3(pixel, 0)));
}

// The step to whichever neighbour is nearer in depth, so that an edge does not tilt the normal.
float3 slope(int2 pixel, int2 along, float3 position)
{
    float3 after  = position_at(pixel + along) - position;
    float3 before = position - position_at(pixel - along);
    float3 f      = g_params.camera_forward.xyz;
    return abs(dot(after, f)) < abs(dot(before, f)) ? after : before;
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.half_size))
    {
        return;
    }
    int2  pixel = int2(min(id.xy * 2 + g_params.offset, g_params.size - 1));
    float depth = g_depth.Load(int3(pixel, 0));
    if (depth == 0.0)
    {
        g_contact[id.xy] = float2(1.0, 0.0);
        return;
    }
    float3 forward  = g_params.camera_forward.xyz;
    float3 position = position_at(pixel);
    float  view_z   = dot(forward, position);
    float3 across   = slope(pixel, int2(1, 0), position);
    float3 down     = slope(pixel, int2(0, 1), position);
    float3 N        = normalize(cross(down, across));
    N *= dot(N, g_params.camera_forward.w != 0.0 ? forward : position) > 0.0 ? -1.0 : 1.0;
    float visibility = 1.0;
    if (dot(N, g_params.sun.xyz) > 0.0)
    {
        // Lifted by a pixel's width, which is also what a depth has to be behind by to block.
        float  footprint = min(length(across), length(down));
        float3 origin    = position + N * footprint;
        float  reach     = g_params.sun.w;
        float  jitter    = noise_of(id.xy, g_params.frame).x;
        // Linear along the ray, so each step only divides and loads.
        float4 clip_from = mul(g_params.view_projection, float4(origin, 1.0));
        float4 clip_over = mul(g_params.view_projection, float4(g_params.sun.xyz * reach, 0.0));
        float  z_from    = dot(forward, origin);
        float  z_over    = dot(forward, g_params.sun.xyz * reach);
        for (uint i = 0; i < g_params.steps; ++i)
        {
            float  t    = (float(i) + jitter) / float(g_params.steps);
            float4 clip = clip_from + clip_over * t;
            if (clip.w <= 0.0)
            {
                break;
            }
            float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
            if (any(uv < 0.0) || any(uv >= 1.0))
            {
                break;
            }
            int2  q    = int2(uv * float2(g_params.size));
            float seen = g_depth.Load(int3(q, 0));
            if (all(q == pixel) || seen == 0.0)
            {
                continue;
            }
            // Behind what the pixel shows, but not so far behind that it passes under it.
            float behind = z_from + z_over * t - view_depth_of(seen);
            if (behind > footprint && behind < reach)
            {
                // The farthest hits fade, so the reach has no edge.
                visibility = saturate(t * 5.0 - 4.0);
                break;
            }
        }
    }
    g_contact[id.xy] = float2(visibility, view_z);
}
