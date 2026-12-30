// The local atlas and the cascades side by side, with their tiles outlined.
struct AtlasTile
{
    float4 rect; // x, y, size, fade
    uint   cascade;
    uint   cached;
    uint2  pad;
};

struct AtlasParams
{
    uint2     size;
    uint      count;
    uint      present;
    AtlasTile tiles[68];
};

ConstantBuffer<AtlasParams> g_params : register(b0, space8);
Texture2D<float>    g_local : register(t0, space9);
Texture2D<float>    g_cascades : register(t1, space9);
RWTexture2D<float4> g_out : register(u2, space9);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.size))
    {
        return;
    }
    float  side   = min(float(g_params.size.x) * 0.5, float(g_params.size.y));
    float2 top    = float2(float(g_params.size.x) * 0.5 - side, (float(g_params.size.y) - side) * 0.5);
    float2 at     = (float2(id.xy) + 0.5 - top) / side;
    uint   map    = at.x >= 1.0 ? 1 : 0;
    float2 uv     = float2(at.x - float(map), at.y);
    float3 colour = float3(0.02, 0.02, 0.03);
    if (all(uv >= 0.0) && all(uv < 1.0) && (g_params.present & (1u << map)) != 0)
    {
        uint width, height;
        if (map == 0)
        {
            g_local.GetDimensions(width, height);
        }
        else
        {
            g_cascades.GetDimensions(width, height);
        }
        int3  texel = int3(uv * float2(width, height), 0);
        float depth = map == 0 ? g_local.Load(texel) : g_cascades.Load(texel);
        // A local map's depths crowd toward one.
        colour = float(0.0).xxx + pow(saturate(1.0 - depth), map == 0 ? 0.35 : 1.0);
        bool used = false;
        for (uint i = 0; i < g_params.count; ++i)
        {
            AtlasTile tile = g_params.tiles[i];
            float2    in_tile = uv - tile.rect.xy;
            if (tile.cascade != map || any(in_tile < 0.0) || any(in_tile >= tile.rect.z))
            {
                continue;
            }
            used = true;
            colour *= 0.25 + 0.75 * tile.rect.w;
            float edge = 2.0 / side;
            if (any(in_tile < edge) || any(in_tile >= tile.rect.z - edge))
            {
                colour = tile.cached != 0 ? float3(0.1, 0.7, 0.2) : float3(1.0, 0.45, 0.05);
            }
        }
        // What no tile holds is left over from earlier.
        colour = used ? colour : colour * 0.15;
    }
    g_out[id.xy] = float4(colour, 1.0);
}
