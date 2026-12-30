// Mip chains the screen space passes march through: the closest depth of each texel's area, and the mean of last
// frame's lit colour.
struct PyramidParams
{
    float colour_scale; // from the colour's pre-exposure to this frame's; 0 when there is none to read
    uint3 _pad;
};

ConstantBuffer<PyramidParams> g_params : register(b0, space8);
Texture2D<float>    g_depth_source : register(t0, space9);
RWTexture2D<float>  g_depth : register(u1, space9);
Texture2D<float4>   g_colour_source : register(t2, space9);
RWTexture2D<float4> g_colour : register(u3, space9);

// The source texels under one destination texel; an odd size leaves its last row and column to the last texel.
void footprint(uint2 id, uint2 source, uint2 size, out uint2 first, out uint2 last)
{
    first = id * 2;
    last.x = id.x + 1 == size.x ? source.x - 1 : first.x + 1;
    last.y = id.y + 1 == size.y ? source.y - 1 : first.y + 1;
}

[numthreads(8, 8, 1)]
void CSDepthBase(uint3 id : SV_DispatchThreadID)
{
    uint2 size;
    g_depth.GetDimensions(size.x, size.y);
    if (any(id.xy >= size))
    {
        return;
    }
    g_depth[id.xy] = g_depth_source.Load(int3(id.xy, 0));
}

[numthreads(8, 8, 1)]
void CSDepthDown(uint3 id : SV_DispatchThreadID)
{
    uint2 source, size;
    g_depth_source.GetDimensions(source.x, source.y);
    g_depth.GetDimensions(size.x, size.y);
    if (any(id.xy >= size))
    {
        return;
    }
    uint2 first, last;
    footprint(id.xy, source, size, first, last);
    float closest = 0.0;
    for (uint y = first.y; y <= last.y; ++y)
    {
        for (uint x = first.x; x <= last.x; ++x)
        {
            closest = max(closest, g_depth_source.Load(int3(x, y, 0)));
        }
    }
    g_depth[id.xy] = closest;
}

[numthreads(8, 8, 1)]
void CSColourBase(uint3 id : SV_DispatchThreadID)
{
    uint2 size;
    g_colour.GetDimensions(size.x, size.y);
    if (any(id.xy >= size))
    {
        return;
    }
    float3 colour = g_colour_source.Load(int3(id.xy, 0)).rgb * g_params.colour_scale;
    // NaN and infinity would stay in a history forever. Tested on the bits, which fast math cannot remove.
    bool broken = any((asuint(colour) & 0x7f800000u) == 0x7f800000u);
    g_colour[id.xy] = float4(broken ? float3(0.0, 0.0, 0.0) : colour, 1.0);
}

[numthreads(8, 8, 1)]
void CSColourDown(uint3 id : SV_DispatchThreadID)
{
    uint2 source, size;
    g_colour_source.GetDimensions(source.x, source.y);
    g_colour.GetDimensions(size.x, size.y);
    if (any(id.xy >= size))
    {
        return;
    }
    uint2 first, last;
    footprint(id.xy, source, size, first, last);
    float4 sum = 0.0;
    for (uint y = first.y; y <= last.y; ++y)
    {
        for (uint x = first.x; x <= last.x; ++x)
        {
            sum += g_colour_source.Load(int3(x, y, 0));
        }
    }
    g_colour[id.xy] = sum / float((last.x - first.x + 1) * (last.y - first.y + 1));
}
