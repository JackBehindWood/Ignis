// What the screen effects found about a surface.
Texture2D<float4>   g_screen_indirect : register(t11, space2); // bounced light, visibility
Texture2D<float4>   g_screen_bent     : register(t12, space2); // bent normal; alpha 0 means no data
Texture2D<float4>   g_screen_specular : register(t13, space2); // reflected light by how sure, and how sure
Texture2D<float>    g_screen_depth    : register(t14, space2); // view depth of the surface they describe

struct ScreenSettings
{
    float direct_occlusion;
    float gi;
};
ConstantBuffer<ScreenSettings> g_screen : register(b0, IG_INDIRECT_SPACE0);

ScreenLight screen_light(float3 world_pos, float3 normal, uint2 pixel_of)
{
    ScreenLight light;
    light.gi               = g_screen.gi != 0.0;
    light.direct_occlusion = g_screen.direct_occlusion;
    light.found      = false;
    light.visibility = 1.0;
    light.bent       = normal;
    light.bounce     = float3(0.0, 0.0, 0.0);

    light.reflected  = float4(0.0, 0.0, 0.0, 0.0);

    // 1x1 and zero where a view has no screen data.
    uint2 size;
    g_screen_depth.GetDimensions(size.x, size.y);
    int2 pixel = int2(min(pixel_of, size - 1));
    if (g_frame.sample_count > 1 && size.x > 1)
    {
        // The data is of each pixel's closest sample. At a silhouette take a neighbour of this surface, or nothing.
        float  depth      = dot(g_frame.cluster_depth_plane.xyz, world_pos) + g_frame.cluster_depth_plane.w;
        int2   offsets[5] = { int2(0, 0), int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1) };
        bool   matched    = false;
        for (uint i = 0; i < 5 && !matched; ++i)
        {
            int2 q = clamp(pixel + offsets[i], int2(0, 0), int2(size) - 1);
            if (abs(g_screen_depth.Load(int3(q, 0)) - depth) < 0.02 * depth)
            {
                pixel   = q;
                matched = true;
            }
        }
        if (!matched)
        {
            return light;
        }
    }

    uint2 specular_size;
    g_screen_specular.GetDimensions(specular_size.x, specular_size.y);
    light.reflected = g_screen_specular.Load(int3(min(uint2(pixel), specular_size - 1), 0));

    uint2 bent_size;
    g_screen_bent.GetDimensions(bent_size.x, bent_size.y);
    int2   texel = int2(min(uint2(pixel), bent_size - 1));
    float4 bent  = g_screen_bent.Load(int3(texel, 0));
    if (bent.a == 0.0)
    {
        return light;
    }
    float4 indirect  = g_screen_indirect.Load(int3(texel, 0));
    light.found      = true;
    light.visibility = indirect.a;
    light.bent       = normalize(bent.xyz * 2.0 - 1.0);
    light.bounce     = indirect.rgb;
    return light;
}
