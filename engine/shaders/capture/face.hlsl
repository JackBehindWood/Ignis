#include <Ignis.hlsl>
#include <IBL.hlsl>

struct FaceParams
{
    float4x4 view_projection; // of the render that looked along this face
    uint     face;
    uint     size;
    float    scale; // undoes the render's pre-exposure
    uint     pad;
};

ConstantBuffer<FaceParams> g_params : register(b0, space8);
Texture2D<float4>          g_color  : register(t0, space9); // resolved, where the scene draws with more samples
RWTexture2D<float4>        g_output : register(u1, space9);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.size))
    {
        return;
    }
    // Found by direction, so that no camera has to agree with the cube on which way is up.
    float3 direction = cube_texel_to_direction(id.xy, g_params.face, float(g_params.size));
    float4 clip      = mul(g_params.view_projection, float4(direction, 0.0));
    float2 ndc       = clip.xy / clip.w;
    int2   at        = int2(float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * g_params.size);
    at               = clamp(at, 0, int(g_params.size) - 1);
    float4 colour = g_color.Load(int3(at, 0));
    g_output[id.xy] = float4(colour.rgb * g_params.scale, colour.a);
}
