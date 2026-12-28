// Counts the pixels of the scene's linear image by the log of their luminance, weighted by the metering mode.
struct HistogramParams
{
    float pre_exposure;
    float metering; // k_meter_*
    float2 _pad;
};
ConstantBuffer<HistogramParams> g_meter     : register(b0, space4);
Texture2D<float4>               g_hdr       : register(t0);
RWStructuredBuffer<uint>        g_histogram : register(u0, space10);

#include "Exposure.hlsl"

static const uint k_meter_average = 0;
static const uint k_meter_spot    = 2;

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint width, height;
    g_hdr.GetDimensions(width, height);
    if (id.x >= width || id.y >= height)
    {
        return;
    }
    float3 colour    = g_hdr.Load(int3(id.xy, 0)).rgb / g_meter.pre_exposure;
    float  luminance = dot(colour, float3(0.2126, 0.7152, 0.0722));
    if (isnan(luminance) || isinf(luminance))
    {
        return;
    }

    // Distance from the middle in units of half the image's height.
    float2 away   = (float2(id.xy) + 0.5 - 0.5 * float2(width, height)) / (0.5 * float(height));
    uint   mode   = uint(g_meter.metering);
    float  weight = 1.0;
    if (mode != k_meter_average)
    {
        weight = mode == k_meter_spot ? (dot(away, away) < 0.04 ? 1.0 : 0.0) : exp(-2.0 * dot(away, away));
    }
    uint count = uint(weight * 16.0 + 0.5);
    if (count != 0)
    {
        uint ignored;
        InterlockedAdd(g_histogram[luminance_bin(luminance)], count, ignored);
    }
}
