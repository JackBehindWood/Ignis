// One cube face's mip from the one above it.
Texture2D<float4>   g_source : register(t0, space9);
RWTexture2D<float4> g_output : register(u1, space9);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    int2 p          = int2(id.xy) * 2;
    g_output[id.xy] = 0.25
                      * (g_source.Load(int3(p, 0)) + g_source.Load(int3(p + int2(1, 0), 0))
                         + g_source.Load(int3(p + int2(0, 1), 0)) + g_source.Load(int3(p + int2(1, 1), 0)));
}
